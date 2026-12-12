#include "net.h"

#include <errno.h>
#include <string.h>

#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/net/mqtt.h>
#include <zephyr/net/net_event.h>
#include <zephyr/net/net_if.h>
#include <zephyr/net/net_ip.h>
#include <zephyr/net/net_mgmt.h>
#include <zephyr/net/socket.h>
#include <zephyr/net/wifi_mgmt.h>
#include <zephyr/sys/atomic.h>
#include <zephyr/sys/printk.h>
#include <zephyr/sys/util.h>

#include "display.h"

LOG_MODULE_REGISTER(net, LOG_LEVEL_INF);

#define NET_THREAD_STACK_SIZE 8192
#define NET_THREAD_PRIORITY   7
#define MAX_SUBSCRIPTIONS     8
#define OUTBOX_LEN            8
#define INBOX_LEN             8
#define MQTT_BUFFER_SIZE      256
#define WATCH_ID_MAX          12
#define LINK_WAIT_S           20
#define CONNACK_WAIT_MS       10000
#define RETRY_DELAY_S         3
#define POLL_MS               100

struct message {
	char topic[NET_TOPIC_MAX];
	char payload[NET_PAYLOAD_MAX];
	uint8_t qos;
	bool retain;
};

struct subscription {
	char filter[NET_TOPIC_MAX];
	net_handler_t handler;
};

/* Outgoing: any thread -> outbox -> net thread -> broker. */
K_MSGQ_DEFINE(outbox, sizeof(struct message), OUTBOX_LEN, 4);
/* Incoming: broker -> net thread -> (ui_call) -> handler on the UI thread. */
K_MEM_SLAB_DEFINE_STATIC(inbox, WB_UP(sizeof(struct message)), INBOX_LEN, 4);

static struct subscription subscriptions[MAX_SUBSCRIPTIONS];
static int subscription_count;
static atomic_t subscriptions_changed;

static char watch_id[WATCH_ID_MAX + 1];
static char will_topic_text[NET_TOPIC_MAX];
static char will_payload_text[NET_PAYLOAD_MAX];

static atomic_t ip_ready;
static atomic_t mqtt_up;
static K_SEM_DEFINE(link_sem, 0, 1);
static struct net_mgmt_event_callback wifi_cb;
static struct net_mgmt_event_callback ipv4_cb;

static struct mqtt_client client;
static struct net_sockaddr_storage broker;
static uint8_t rx_buffer[MQTT_BUFFER_SIZE];
static uint8_t tx_buffer[MQTT_BUFFER_SIZE];
static struct mqtt_topic will_topic;
static struct mqtt_utf8 will_message;
static bool connack_seen;
static uint16_t next_message_id = 1;

K_THREAD_STACK_DEFINE(net_stack, NET_THREAD_STACK_SIZE);
static struct k_thread net_thread;

/* ------------------------------------------------------------------ watch id */

static bool watch_id_is_valid(const char *id)
{
	const size_t len = strlen(id);

	if (len == 0 || len > WATCH_ID_MAX) {
		return false;
	}
	for (size_t i = 0; i < len; i++) {
		const char c = id[i];

		if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9'))) {
			return false;
		}
	}
	return true;
}

const char *net_watch_id(void)
{
	if (watch_id[0] != '\0') {
		return watch_id;
	}

	if (watch_id_is_valid(CONFIG_HACKTOR_WATCH_ID)) {
		strcpy(watch_id, CONFIG_HACKTOR_WATCH_ID);
		return watch_id;
	}
	if (sizeof(CONFIG_HACKTOR_WATCH_ID) > 1) {
		printk("net: watch id '%s' is not [a-z0-9]{1,12}, using the MAC address\n",
		       CONFIG_HACKTOR_WATCH_ID);
	}

	/* No usable id configured: the last three bytes of the MAC address. */
	struct net_if *iface = net_if_get_wifi_sta();
	const struct net_linkaddr *mac = (iface != NULL) ? net_if_get_link_addr(iface) : NULL;

	if (mac != NULL && mac->len >= 3) {
		snprintk(watch_id, sizeof(watch_id), "w%02x%02x%02x", mac->addr[mac->len - 3],
			 mac->addr[mac->len - 2], mac->addr[mac->len - 1]);
	} else {
		strcpy(watch_id, "w000000");
	}
	return watch_id;
}

/* ------------------------------------------------------------- subscriptions */

/* MQTT topic matching: '+' is one level, a final '#' is everything below. */
static bool topic_matches(const char *filter, const char *topic)
{
	while (*filter != '\0') {
		if (*filter == '#') {
			return true;
		}
		if (*filter == '+') {
			while (*topic != '\0' && *topic != '/') {
				topic++;
			}
			filter++;
			continue;
		}
		if (*filter != *topic) {
			return false;
		}
		filter++;
		topic++;
	}
	return *topic == '\0';
}

int net_subscribe(const char *topic_filter, net_handler_t handler)
{
	if (topic_filter == NULL || handler == NULL || strlen(topic_filter) >= NET_TOPIC_MAX) {
		return -EINVAL;
	}
	if (subscription_count >= MAX_SUBSCRIPTIONS) {
		printk("net: too many subscriptions, '%s' ignored\n", topic_filter);
		return -ENOMEM;
	}

	strcpy(subscriptions[subscription_count].filter, topic_filter);
	subscriptions[subscription_count].handler = handler;
	subscription_count++;
	atomic_set(&subscriptions_changed, 1);
	return 0;
}

/* Runs on the UI thread, LVGL lock held. */
static void dispatch_on_ui(void *arg)
{
	struct message *msg = arg;

	for (int i = 0; i < subscription_count; i++) {
		if (topic_matches(subscriptions[i].filter, msg->topic)) {
			subscriptions[i].handler(msg->topic, msg->payload);
		}
	}
	k_mem_slab_free(&inbox, msg);
}

/* ------------------------------------------------------------------- publish */

static int queue_message(const char *topic, const char *payload, int qos, bool retain)
{
	struct message msg;

	if (topic == NULL || payload == NULL || strlen(topic) >= NET_TOPIC_MAX ||
	    strlen(payload) >= NET_PAYLOAD_MAX) {
		return -EINVAL;
	}
	if (!net_is_connected()) {
		return -ENOTCONN;
	}

	strcpy(msg.topic, topic);
	strcpy(msg.payload, payload);
	msg.qos = (qos == NET_QOS_1) ? MQTT_QOS_1_AT_LEAST_ONCE : MQTT_QOS_0_AT_MOST_ONCE;
	msg.retain = retain;

	return k_msgq_put(&outbox, &msg, K_NO_WAIT);
}

int net_publish(const char *topic, const char *payload, int qos)
{
	return queue_message(topic, payload, qos, false);
}

int net_publish_retained(const char *topic, const char *payload)
{
	return queue_message(topic, payload, NET_QOS_0, true);
}

int net_set_last_will(const char *topic, const char *payload)
{
	if (topic == NULL || payload == NULL || strlen(topic) >= NET_TOPIC_MAX ||
	    strlen(payload) >= NET_PAYLOAD_MAX) {
		return -EINVAL;
	}

	strcpy(will_topic_text, topic);
	strcpy(will_payload_text, payload);
	return 0;
}

bool net_is_connected(void)
{
	return atomic_get(&mqtt_up) != 0;
}

static uint16_t new_message_id(void)
{
	if (next_message_id == 0) {
		next_message_id = 1;
	}
	return next_message_id++;
}

static int send_message(const struct message *msg)
{
	struct mqtt_publish_param param = {0};

	param.message.topic.topic.utf8 = (const uint8_t *)msg->topic;
	param.message.topic.topic.size = strlen(msg->topic);
	param.message.topic.qos = msg->qos;
	param.message.payload.data = (uint8_t *)msg->payload;
	param.message.payload.len = strlen(msg->payload);
	param.message_id = new_message_id();
	param.retain_flag = msg->retain ? 1U : 0U;

	return mqtt_publish(&client, &param);
}

/* --------------------------------------------------------------------- Wi-Fi */

static void wifi_event_cb(struct net_mgmt_event_callback *cb, uint64_t event,
			  struct net_if *iface)
{
	ARG_UNUSED(cb);
	ARG_UNUSED(iface);

	if (event == NET_EVENT_WIFI_DISCONNECT_RESULT) {
		if (atomic_set(&ip_ready, 0) != 0) {
			LOG_WRN("Wi-Fi lost");
		}
	}
}

static void ipv4_event_cb(struct net_mgmt_event_callback *cb, uint64_t event,
			  struct net_if *iface)
{
	char text[NET_IPV4_ADDR_LEN];

	ARG_UNUSED(cb);

	if (event == NET_EVENT_IPV4_DHCP_BOUND) {
		LOG_INF("Wi-Fi up, address %s",
			net_addr_ntop(NET_AF_INET, &iface->config.dhcpv4.requested_ip, text,
				      sizeof(text)));
		atomic_set(&ip_ready, 1);
		k_sem_give(&link_sem);
	}
}

static int wifi_request_connect(void)
{
	static const char ssid[] = CONFIG_HACKTOR_WIFI_SSID;
	static const char psk[] = CONFIG_HACKTOR_WIFI_PSK;
	struct net_if *iface = net_if_get_wifi_sta();
	struct wifi_connect_req_params params = {0};
	int ret;

	if (iface == NULL) {
		return -ENODEV;
	}

	params.ssid = (const uint8_t *)ssid;
	params.ssid_length = strlen(ssid);
	params.psk = (const uint8_t *)psk;
	params.psk_length = strlen(psk);
	params.security = (params.psk_length > 0) ? WIFI_SECURITY_TYPE_PSK
						  : WIFI_SECURITY_TYPE_NONE;
	params.channel = WIFI_CHANNEL_ANY;
	params.band = WIFI_FREQ_BAND_2_4_GHZ;

	LOG_INF("joining Wi-Fi '%s'", ssid);
	ret = net_mgmt(NET_REQUEST_WIFI_CONNECT, iface, &params, sizeof(params));
	if (ret == -EALREADY) {
		/* The driver is already trying, and keeps retrying by itself. */
		return 0;
	}
	return ret;
}

/* ---------------------------------------------------------------------- MQTT */

/* Copy the payload out of the socket, dropping whatever does not fit. */
static int read_payload(uint32_t length, char *out, size_t out_size)
{
	uint8_t discard[32];
	size_t stored = 0;

	while (length > 0) {
		const bool fits = stored < out_size - 1;
		const size_t room = fits ? out_size - 1 - stored : sizeof(discard);
		const size_t want = MIN(length, room);
		const int got = mqtt_read_publish_payload_blocking(
			&client, fits ? (void *)&out[stored] : (void *)discard, want);

		if (got <= 0) {
			return (got < 0) ? got : -EIO;
		}
		if (fits) {
			stored += got;
		}
		length -= got;
	}

	out[stored] = '\0';
	return 0;
}

static void handle_publish(const struct mqtt_publish_param *pub)
{
	const size_t topic_len = MIN(pub->message.topic.topic.size, NET_TOPIC_MAX - 1);
	struct message scratch;
	struct message *msg;

	/* Always read the payload, even with nowhere to put it: it is in the socket. */
	if (k_mem_slab_alloc(&inbox, (void **)&msg, K_NO_WAIT) != 0) {
		LOG_WRN("inbox full, message dropped");
		(void)read_payload(pub->message.payload.len, scratch.payload,
				   sizeof(scratch.payload));
		msg = NULL;
	} else {
		memcpy(msg->topic, pub->message.topic.topic.utf8, topic_len);
		msg->topic[topic_len] = '\0';
		if (read_payload(pub->message.payload.len, msg->payload, sizeof(msg->payload)) < 0 ||
		    ui_call(dispatch_on_ui, msg) < 0) {
			k_mem_slab_free(&inbox, msg);
		}
	}

	if (pub->message.topic.qos == MQTT_QOS_1_AT_LEAST_ONCE) {
		const struct mqtt_puback_param ack = {.message_id = pub->message_id};

		(void)mqtt_publish_qos1_ack(&client, &ack);
	}
}

static void mqtt_event_cb(struct mqtt_client *c, const struct mqtt_evt *evt)
{
	ARG_UNUSED(c);

	switch (evt->type) {
	case MQTT_EVT_CONNACK:
		connack_seen = true;
		if (evt->result == 0 &&
		    evt->param.connack.return_code == MQTT_CONNECTION_ACCEPTED) {
			atomic_set(&mqtt_up, 1);
		} else {
			LOG_ERR("broker refused the connection (%d, code %u)", evt->result,
				evt->param.connack.return_code);
		}
		break;
	case MQTT_EVT_DISCONNECT:
		atomic_set(&mqtt_up, 0);
		break;
	case MQTT_EVT_PUBLISH:
		handle_publish(&evt->param.publish);
		break;
	default:
		break;
	}
}

static int resolve_broker(void)
{
	struct net_sockaddr_in *addr4 = (struct net_sockaddr_in *)&broker;
	struct zsock_addrinfo hints = {
		.ai_family = NET_AF_INET,
		.ai_socktype = NET_SOCK_STREAM,
	};
	struct zsock_addrinfo *result = NULL;
	char port[8];

	memset(&broker, 0, sizeof(broker));

	/* A plain IPv4 address needs no DNS. */
	if (zsock_inet_pton(NET_AF_INET, CONFIG_HACKTOR_MQTT_BROKER, &addr4->sin_addr) == 1) {
		addr4->sin_family = NET_AF_INET;
		addr4->sin_port = net_htons(CONFIG_HACKTOR_MQTT_PORT);
		return 0;
	}

	snprintk(port, sizeof(port), "%d", CONFIG_HACKTOR_MQTT_PORT);
	if (zsock_getaddrinfo(CONFIG_HACKTOR_MQTT_BROKER, port, &hints, &result) != 0 ||
	    result == NULL) {
		LOG_ERR("cannot resolve '%s'", CONFIG_HACKTOR_MQTT_BROKER);
		return -EHOSTUNREACH;
	}

	memcpy(&broker, result->ai_addr, MIN(result->ai_addrlen, sizeof(broker)));
	zsock_freeaddrinfo(result);
	return 0;
}

/* Wait up to timeout_ms for data from the broker and process it. */
static int mqtt_wait(int timeout_ms)
{
	struct zsock_pollfd fd = {
		.fd = client.transport.tcp.sock,
		.events = ZSOCK_POLLIN,
	};
	const int ret = zsock_poll(&fd, 1, timeout_ms);

	if (ret < 0) {
		return -errno;
	}
	if (ret == 0) {
		return 0;
	}
	if ((fd.revents & (ZSOCK_POLLERR | ZSOCK_POLLHUP | ZSOCK_POLLNVAL)) != 0) {
		return -ECONNRESET;
	}
	return mqtt_input(&client);
}

static int send_subscriptions(void)
{
	struct mqtt_topic topics[MAX_SUBSCRIPTIONS];
	struct mqtt_subscription_list list = {
		.list = topics,
		.list_count = subscription_count,
		.message_id = new_message_id(),
	};

	atomic_set(&subscriptions_changed, 0);
	if (subscription_count == 0) {
		return 0;
	}

	for (int i = 0; i < subscription_count; i++) {
		topics[i].topic.utf8 = (const uint8_t *)subscriptions[i].filter;
		topics[i].topic.size = strlen(subscriptions[i].filter);
		topics[i].qos = MQTT_QOS_0_AT_MOST_ONCE;
	}

	return mqtt_subscribe(&client, &list);
}

/* One connection to the broker, from connect to the moment it breaks. */
static int mqtt_session(void)
{
	struct message msg;
	int64_t deadline;
	int ret;

	ret = resolve_broker();
	if (ret < 0) {
		return ret;
	}

	mqtt_client_init(&client);
	client.broker = &broker;
	client.evt_cb = mqtt_event_cb;
	client.client_id.utf8 = (const uint8_t *)net_watch_id();
	client.client_id.size = strlen(net_watch_id());
	client.protocol_version = MQTT_VERSION_3_1_1;
	client.rx_buf = rx_buffer;
	client.rx_buf_size = sizeof(rx_buffer);
	client.tx_buf = tx_buffer;
	client.tx_buf_size = sizeof(tx_buffer);
	client.transport.type = MQTT_TRANSPORT_NON_SECURE;

	if (will_topic_text[0] != '\0') {
		will_topic.topic.utf8 = (const uint8_t *)will_topic_text;
		will_topic.topic.size = strlen(will_topic_text);
		will_topic.qos = MQTT_QOS_0_AT_MOST_ONCE;
		will_message.utf8 = (const uint8_t *)will_payload_text;
		will_message.size = strlen(will_payload_text);
		client.will_topic = &will_topic;
		client.will_message = &will_message;
		client.will_retain = 1;
	}

	LOG_INF("connecting to MQTT broker %s:%d as '%s'", CONFIG_HACKTOR_MQTT_BROKER,
		CONFIG_HACKTOR_MQTT_PORT, net_watch_id());
	connack_seen = false;
	ret = mqtt_connect(&client);
	if (ret < 0) {
		LOG_ERR("broker unreachable: %d", ret);
		return ret;
	}

	deadline = k_uptime_get() + CONNACK_WAIT_MS;
	while (!connack_seen && k_uptime_get() < deadline) {
		ret = mqtt_wait(500);
		if (ret < 0) {
			break;
		}
	}
	if (!net_is_connected()) {
		(void)mqtt_abort(&client);
		return (ret < 0) ? ret : -ETIMEDOUT;
	}

	LOG_INF("MQTT connected");
	k_msgq_purge(&outbox);
	atomic_set(&subscriptions_changed, 1);

	while (net_is_connected() && atomic_get(&ip_ready) != 0) {
		if (atomic_get(&subscriptions_changed) != 0) {
			ret = send_subscriptions();
			if (ret < 0) {
				break;
			}
		}

		while (k_msgq_get(&outbox, &msg, K_NO_WAIT) == 0) {
			ret = send_message(&msg);
			if (ret < 0) {
				break;
			}
		}
		if (ret < 0) {
			break;
		}

		ret = mqtt_wait(POLL_MS);
		if (ret < 0) {
			break;
		}

		/* Sends a keep-alive ping when one is due; -EAGAIN means "not yet". */
		ret = mqtt_live(&client);
		if (ret < 0 && ret != -EAGAIN) {
			break;
		}
		ret = 0;
	}

	LOG_WRN("MQTT connection closed (%d)", ret);
	(void)mqtt_abort(&client);
	atomic_set(&mqtt_up, 0);
	return ret;
}

/* -------------------------------------------------------------------- thread */

static void net_thread_fn(void *arg1, void *arg2, void *arg3)
{
	bool requested = false;

	ARG_UNUSED(arg1);
	ARG_UNUSED(arg2);
	ARG_UNUSED(arg3);

	while (1) {
		if (atomic_get(&ip_ready) == 0) {
			if (!requested) {
				const int ret = wifi_request_connect();

				requested = (ret == 0);
				if (ret < 0) {
					LOG_ERR("Wi-Fi connect request failed: %d", ret);
				}
			}
			if (k_sem_take(&link_sem, K_SECONDS(LINK_WAIT_S)) != 0) {
				LOG_WRN("still no Wi-Fi: check the network name and password");
			}
			continue;
		}

		(void)mqtt_session();
		k_sleep(K_SECONDS(RETRY_DELAY_S));
	}
}

int net_start(void)
{
	if (sizeof(CONFIG_HACKTOR_WIFI_SSID) <= 1 || sizeof(CONFIG_HACKTOR_MQTT_BROKER) <= 1) {
		printk("net: Wi-Fi name or broker address missing (see local.conf.example), "
		       "radio stays off\n");
		return -ENOTSUP;
	}

	net_mgmt_init_event_callback(&wifi_cb, wifi_event_cb, NET_EVENT_WIFI_DISCONNECT_RESULT);
	net_mgmt_add_event_callback(&wifi_cb);
	net_mgmt_init_event_callback(&ipv4_cb, ipv4_event_cb, NET_EVENT_IPV4_DHCP_BOUND);
	net_mgmt_add_event_callback(&ipv4_cb);

	k_thread_create(&net_thread, net_stack, K_THREAD_STACK_SIZEOF(net_stack), net_thread_fn,
			NULL, NULL, NULL, NET_THREAD_PRIORITY, 0, K_NO_WAIT);
	k_thread_name_set(&net_thread, "net");
	return 0;
}
