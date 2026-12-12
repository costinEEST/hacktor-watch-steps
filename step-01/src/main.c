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

/*
 * TODO 1.1: add a shell command called "hello" that answers with
 * "Hello from <your name>'s watch!".
 *
 * 1. Write the handler:
 *        static int cmd_hello(const struct shell *sh, size_t argc, char **argv)
 *    Print with shell_print(sh, "...", ...) and return 0.
 *    Your name is the string CONFIG_HACKTOR_OWNER.
 * 2. Register it, below the handler:
 *        SHELL_CMD_REGISTER(hello, NULL, "Say hello", cmd_hello);
 */
