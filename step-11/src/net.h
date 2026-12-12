/*
 * Net: Wi-Fi + MQTT, running on its own thread.
 *
 * This module is provided ready-made. What you need from it:
 *
 *   net_subscribe("some/topic", handler);   before net_start()
 *   net_start();
 *   net_publish("some/topic", "text", NET_QOS_0);
 *
 * Handlers run on the UI thread with the LVGL lock held, so they may call
 * LVGL functions directly. Keep them short: while a handler runs, the screen
 * does not redraw.
 *
 * Wi-Fi name, password, broker address and watch id come from local.conf.
 */

#ifndef HACKTOR_NET_H_
#define HACKTOR_NET_H_

#include <stdbool.h>

#define NET_TOPIC_MAX   64 /* bytes, including the final '\0' */
#define NET_PAYLOAD_MAX 96

/* Delivery guarantee: 0 = at most once, 1 = at least once (the broker confirms). */
#define NET_QOS_0 0
#define NET_QOS_1 1

/* topic and payload are '\0'-terminated text, valid only during the call. */
typedef void (*net_handler_t)(const char *topic, const char *payload);

/* This watch's id: CONFIG_HACKTOR_WATCH_ID, or one made from the MAC address. */
const char *net_watch_id(void);

/*
 * Call handler for every message on a topic. The MQTT wildcards work:
 * '+' matches one level, '#' matches the rest ("hacktor/notify/#").
 */
int net_subscribe(const char *topic_filter, net_handler_t handler);

/* Start the network thread: join the Wi-Fi, connect to the broker, reconnect as needed. */
int net_start(void);

/* Queue a message for sending. Returns at once, from any thread. */
int net_publish(const char *topic, const char *payload, int qos);

/* Same, and the broker keeps the message for clients that subscribe later. */
int net_publish_retained(const char *topic, const char *payload);

/* Message the broker publishes on our behalf if the watch drops off the network. */
int net_set_last_will(const char *topic, const char *payload);

/* True while the watch is connected to the MQTT broker. */
bool net_is_connected(void);

#endif /* HACKTOR_NET_H_ */
