/*
 * Hacktor Watch workshop firmware.
 *
 * main() brings the hardware up one module at a time and wires the modules
 * together.
 */

#include <stdlib.h>
#include <string.h>

#include <zephyr/kernel.h>
#include <zephyr/shell/shell.h>
#include <zephyr/sys/printk.h>

int main(void)
{
	printk("\nHacktor Watch, step %d. Owner: %s\n", CONFIG_HACKTOR_STEP, CONFIG_HACKTOR_OWNER);

	return 0;
}

/* ---------------------------------------------------------------- shell */

/* TODO 1.1 (done): a shell command "hello" that greets with the owner's name. */
static int cmd_hello(const struct shell *sh, size_t argc, char **argv)
{
	ARG_UNUSED(argc);
	ARG_UNUSED(argv);

	shell_print(sh, "Hello from %s's watch!", CONFIG_HACKTOR_OWNER);
	return 0;
}
SHELL_CMD_REGISTER(hello, NULL, "Say hello", cmd_hello);
