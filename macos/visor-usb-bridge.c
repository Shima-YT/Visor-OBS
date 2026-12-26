// SPDX-License-Identifier: GPL-3.0-only
// USB network (RNDIS) bridge for the DJI Goggles 3 on macOS.
//
// macOS has no RNDIS driver. This program talks to the goggles' RNDIS interfaces
// through libusb and moves IP packets to and from a utun interface with the address
// 192.168.60.1, so that any app can reach the goggles at 192.168.60.2.
//
// It needs administrator rights to create the interface:  sudo ./visor-usb-bridge
// Nothing is installed. The interface disappears when the program ends (Ctrl+C).

#include <arpa/inet.h>
#include <errno.h>
#include <net/if_utun.h>
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/kern_control.h>
#include <sys/socket.h>
#include <sys/sys_domain.h>
#include <unistd.h>
#include <libusb.h>

enum {
	VENDOR_ID = 0x2CA3,
	PRODUCT_ID = 0x0020,
	CONTROL_INTERFACE = 0,
	DATA_INTERFACE = 1,
	RNDIS_PACKET = 1,
	RNDIS_INITIALIZE = 2,
	RNDIS_QUERY = 4,
	RNDIS_SET = 5,
	OID_PERMANENT_ADDRESS = 0x01010101,
	OID_PACKET_FILTER = 0x0001010E,
	PACKET_FILTER = 0x01 | 0x02 | 0x08 | 0x20, // directed, multicast, all multicast, broadcast
	RNDIS_HEADER = 44,
	ETHERNET_HEADER = 14,
	MTU = 1500,
	PACKET_BUFFER = 2048,
	SEND_TRANSFERS = 32,
	RECEIVE_TRANSFERS = 32,
	MAX_ERRORS = 50,
};
#define RNDIS_COMPLETE 0x80000000u

static const uint8_t host_mac[6] = {0x02, 0x00, 0x00, 0x60, 0x3c, 0x01};
static const uint8_t host_ip[4] = {192, 168, 60, 1};
static const uint8_t goggles_ip[4] = {192, 168, 60, 2};

static libusb_context *usb;
static libusb_device_handle *device;
static uint8_t notify_endpoint, in_endpoint, out_endpoint;
static uint16_t out_packet_size;
static uint32_t receive_size, request_id;
static int tunnel = -1;
static uint8_t goggles_mac[6];

static atomic_bool quit;      // the user asked to stop
static atomic_bool connected; // cleared when the USB link is lost
static atomic_int in_flight;
static atomic_ullong received_bytes;
static int receive_errors;

static struct libusb_transfer *receives[RECEIVE_TRANSFERS], *sends[SEND_TRANSFERS];
static struct libusb_transfer *idle[SEND_TRANSFERS];
static int idle_count;
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t idle_changed = PTHREAD_COND_INITIALIZER;

static void put32(uint8_t *p, uint32_t v)
{
	p[0] = (uint8_t)v;
	p[1] = (uint8_t)(v >> 8);
	p[2] = (uint8_t)(v >> 16);
	p[3] = (uint8_t)(v >> 24);
}
static uint32_t get32(const uint8_t *p)
{
	return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static void link_lost(void)
{
	pthread_mutex_lock(&lock);
	connected = false;
	pthread_cond_broadcast(&idle_changed);
	pthread_mutex_unlock(&lock);
}

// ---- RNDIS control messages ----------------------------------------------

// Sends one request. Returns the reply length, or -1.
static int rndis_request(uint32_t type, const uint8_t *body, int body_size, uint8_t *reply, int capacity)
{
	uint8_t message[64];
	const uint32_t id = ++request_id;
	put32(message, type);
	put32(message + 4, 12 + (uint32_t)body_size);
	put32(message + 8, id);
	memcpy(message + 12, body, (size_t)body_size);
	if (libusb_control_transfer(device, 0x21, 0, 0, CONTROL_INTERFACE, message, (uint16_t)(12 + body_size), 2000) < 0)
		return -1;
	for (int attempt = 0; attempt < 20 && !quit; ++attempt) {
		uint8_t note[16];
		int count;
		if (notify_endpoint)
			libusb_interrupt_transfer(device, notify_endpoint, note, sizeof note, &count, 200);
		const int size = libusb_control_transfer(device, 0xA1, 1, 0, CONTROL_INTERFACE, reply, (uint16_t)capacity, 2000);
		if (size == LIBUSB_ERROR_NO_DEVICE) return -1;
		if (size >= 16 && get32(reply) == (type | RNDIS_COMPLETE) && get32(reply + 8) == id)
			return get32(reply + 12) == 0 ? size : -1;
	}
	return -1;
}

static bool rndis_start(void)
{
	uint8_t body[32] = {0}, reply[1025];
	put32(body, 1); // RNDIS version 1.0
	put32(body + 8, 0x4000);
	if (rndis_request(RNDIS_INITIALIZE, body, 12, reply, sizeof reply) < 40) return false;
	receive_size = get32(reply + 36);
	if (receive_size < PACKET_BUFFER) receive_size = PACKET_BUFFER;
	if (receive_size > 0x10000) receive_size = 0x10000;

	memset(body, 0, sizeof body);
	put32(body, OID_PERMANENT_ADDRESS);
	put32(body + 8, 20);
	const int size = rndis_request(RNDIS_QUERY, body, 16, reply, sizeof reply);
	if (size < 24) return false;
	const uint64_t address = 8 + (uint64_t)get32(reply + 20);
	if (get32(reply + 16) < 6 || address + 6 > (uint64_t)size) return false;
	memcpy(goggles_mac, reply + address, 6);

	memset(body, 0, sizeof body);
	put32(body, OID_PACKET_FILTER);
	put32(body + 4, 4);
	put32(body + 8, 20);
	put32(body + 16, PACKET_FILTER);
	return rndis_request(RNDIS_SET, body, 20, reply, sizeof reply) >= 0;
}

// ---- Mac to goggles ------------------------------------------------------

static void release_send(struct libusb_transfer *transfer)
{
	pthread_mutex_lock(&lock);
	idle[idle_count++] = transfer;
	pthread_cond_signal(&idle_changed);
	pthread_mutex_unlock(&lock);
}

static void LIBUSB_CALL send_done(struct libusb_transfer *transfer)
{
	if (transfer->status == LIBUSB_TRANSFER_NO_DEVICE) link_lost();
	release_send(transfer);
	--in_flight;
}

static void send_frame(const uint8_t *frame, int size)
{
	pthread_mutex_lock(&lock);
	while (idle_count == 0 && connected) pthread_cond_wait(&idle_changed, &lock);
	if (!connected) {
		pthread_mutex_unlock(&lock);
		return;
	}
	struct libusb_transfer *transfer = idle[--idle_count];
	++in_flight;
	pthread_mutex_unlock(&lock);

	int total = RNDIS_HEADER + size;
	if (total % out_packet_size == 0) ++total; // one padding byte avoids a zero-length packet
	uint8_t *p = transfer->buffer;
	memset(p, 0, RNDIS_HEADER);
	put32(p, RNDIS_PACKET);
	put32(p + 4, (uint32_t)total);
	put32(p + 8, RNDIS_HEADER - 8);
	put32(p + 12, (uint32_t)size);
	memcpy(p + RNDIS_HEADER, frame, (size_t)size);
	if (total > RNDIS_HEADER + size) p[total - 1] = 0;
	transfer->length = total;
	if (libusb_submit_transfer(transfer) != 0) {
		release_send(transfer);
		--in_flight;
	}
}

static void send_arp(uint8_t operation, const uint8_t *target_mac, const uint8_t *target_ip)
{
	static const uint8_t broadcast[6] = {0xff, 0xff, 0xff, 0xff, 0xff, 0xff};
	uint8_t frame[42] = {[12] = 0x08, 0x06, 0, 1, 0x08, 0, 6, 4, 0, operation};
	memcpy(frame, target_mac ? target_mac : broadcast, 6);
	memcpy(frame + 6, host_mac, 6);
	memcpy(frame + 22, host_mac, 6);
	memcpy(frame + 28, host_ip, 4);
	if (target_mac) memcpy(frame + 32, target_mac, 6);
	memcpy(frame + 38, target_ip, 4);
	send_frame(frame, sizeof frame);
}

static void *read_tunnel(void *unused)
{
	(void)unused;
	uint8_t packet[4 + MTU], frame[ETHERNET_HEADER + MTU];
	while (connected) {
		struct pollfd ready = {tunnel, POLLIN, 0};
		if (poll(&ready, 1, 200) <= 0) continue;
		const ssize_t size = read(tunnel, packet, sizeof packet);
		uint32_t family;
		if (size <= 4) continue;
		memcpy(&family, packet, 4);
		if (ntohl(family) != AF_INET) continue;
		pthread_mutex_lock(&lock);
		memcpy(frame, goggles_mac, 6);
		pthread_mutex_unlock(&lock);
		memcpy(frame + 6, host_mac, 6);
		frame[12] = 0x08;
		frame[13] = 0x00;
		memcpy(frame + ETHERNET_HEADER, packet + 4, (size_t)size - 4);
		send_frame(frame, ETHERNET_HEADER + (int)size - 4);
	}
	return NULL;
}

// ---- Goggles to Mac ------------------------------------------------------

static bool arp_reply_needed;

static void receive_frame(const uint8_t *frame, uint32_t size)
{
	if (size < ETHERNET_HEADER) return;
	const int type = frame[12] << 8 | frame[13];
	if (type == 0x0806 && size >= 42) {
		if (memcmp(frame + 28, goggles_ip, 4) != 0) return;
		pthread_mutex_lock(&lock);
		memcpy(goggles_mac, frame + 22, 6);
		// Answered by the main thread: this one must never wait for a free transfer.
		if (frame[21] == 1 && memcmp(frame + 38, host_ip, 4) == 0) arp_reply_needed = true;
		pthread_mutex_unlock(&lock);
	} else if (type == 0x0800 && size <= ETHERNET_HEADER + MTU) {
		uint8_t packet[4 + MTU];
		const uint32_t family = htonl(AF_INET);
		const size_t length = size - ETHERNET_HEADER;
		memcpy(packet, &family, 4);
		memcpy(packet + 4, frame + ETHERNET_HEADER, length);
		if (write(tunnel, packet, length + 4) > 0) received_bytes += length;
	}
}

static void receive_messages(const uint8_t *data, uint32_t size)
{
	while (size >= RNDIS_HEADER) {
		const uint32_t length = get32(data + 4);
		const uint64_t offset = 8 + (uint64_t)get32(data + 8);
		const uint32_t frame_size = get32(data + 12);
		if (get32(data) != RNDIS_PACKET || length < RNDIS_HEADER || length > size) return;
		if (offset + frame_size <= length) receive_frame(data + offset, frame_size);
		data += length;
		size -= length;
	}
}

static void LIBUSB_CALL receive_done(struct libusb_transfer *transfer)
{
	if (transfer->status == LIBUSB_TRANSFER_COMPLETED) {
		receive_errors = 0;
		receive_messages(transfer->buffer, (uint32_t)transfer->actual_length);
	} else if (transfer->status == LIBUSB_TRANSFER_NO_DEVICE || transfer->status == LIBUSB_TRANSFER_STALL ||
		   ++receive_errors >= MAX_ERRORS) {
		link_lost();
	}
	if (!connected || libusb_submit_transfer(transfer) != 0) {
		if (connected) link_lost();
		--in_flight;
	}
}

static void *handle_usb(void *unused)
{
	(void)unused;
	struct timeval wait = {0, 100000};
	// Transfers must all come back before their buffers can be released.
	while (connected || in_flight > 0) libusb_handle_events_timeout(usb, &wait);
	return NULL;
}

// ---- Connection ----------------------------------------------------------

#ifndef VISOR_BRIDGE_TEST
static bool open_tunnel(char *name, socklen_t capacity)
{
	struct ctl_info info = {0};
	tunnel = socket(PF_SYSTEM, SOCK_DGRAM, SYSPROTO_CONTROL);
	if (tunnel < 0) return false;
	strlcpy(info.ctl_name, UTUN_CONTROL_NAME, sizeof info.ctl_name);
	if (ioctl(tunnel, CTLIOCGINFO, &info) < 0) return false;
	struct sockaddr_ctl address = {.sc_len = sizeof address, .sc_family = AF_SYSTEM,
		.ss_sysaddr = AF_SYS_CONTROL, .sc_id = info.ctl_id};
	if (connect(tunnel, (struct sockaddr *)&address, sizeof address) < 0) return false;
	if (getsockopt(tunnel, SYSPROTO_CONTROL, UTUN_OPT_IFNAME, name, &capacity) < 0) return false;
	char command[128];
	snprintf(command, sizeof command, "/sbin/ifconfig %s 192.168.60.1 192.168.60.2 mtu %d up", name, MTU);
	return system(command) == 0;
}
#endif

static bool find_endpoints(void)
{
	struct libusb_config_descriptor *config;
	notify_endpoint = in_endpoint = out_endpoint = 0;
	if (libusb_get_active_config_descriptor(libusb_get_device(device), &config) != 0) return false;
	for (int i = 0; i < config->bNumInterfaces; ++i) {
		if (config->interface[i].num_altsetting < 1) continue;
		const struct libusb_interface_descriptor *interface = &config->interface[i].altsetting[0];
		for (int e = 0; e < interface->bNumEndpoints; ++e) {
			const struct libusb_endpoint_descriptor *endpoint = &interface->endpoint[e];
			const bool input = endpoint->bEndpointAddress & LIBUSB_ENDPOINT_IN;
			if (interface->bInterfaceNumber == CONTROL_INTERFACE && input) {
				notify_endpoint = endpoint->bEndpointAddress;
			} else if (interface->bInterfaceNumber == DATA_INTERFACE && input) {
				in_endpoint = endpoint->bEndpointAddress;
			} else if (interface->bInterfaceNumber == DATA_INTERFACE) {
				out_endpoint = endpoint->bEndpointAddress;
				out_packet_size = endpoint->wMaxPacketSize;
			}
		}
	}
	libusb_free_config_descriptor(config);
	return in_endpoint && out_endpoint && out_packet_size;
}

// Prints a message once, not on every attempt.
static void report(const char *message)
{
	static const char *last;
	if (last != message && message) printf("%s\n", message);
	last = message;
}

static bool open_goggles(void)
{
	device = libusb_open_device_with_vid_pid(usb, VENDOR_ID, PRODUCT_ID);
	if (!device) {
		report("Waiting for the goggles. Turn them on and connect the USB cable.");
		return false;
	}
	for (int i = CONTROL_INTERFACE; i <= DATA_INTERFACE; ++i) {
		if (libusb_kernel_driver_active(device, i) == 1) libusb_detach_kernel_driver(device, i);
		if (libusb_claim_interface(device, i) != 0) {
			report("The goggles' USB network is in use. Close other bridges, such as Visor PC Sim.");
			libusb_close(device);
			return false;
		}
	}
	if (find_endpoints() && rndis_start()) return true;
	report("The goggles did not answer. Trying again. If this continues, reconnect the USB cable.");
	libusb_close(device);
	return false;
}

static struct libusb_transfer *new_transfer(uint8_t endpoint, int size, libusb_transfer_cb_fn done, unsigned timeout)
{
	struct libusb_transfer *transfer = libusb_alloc_transfer(0);
	uint8_t *buffer = malloc((size_t)size);
	if (!transfer || !buffer) abort();
	libusb_fill_bulk_transfer(transfer, device, endpoint, buffer, size, done, NULL, timeout);
	return transfer;
}

static void free_transfer(struct libusb_transfer *transfer)
{
	free(transfer->buffer);
	libusb_free_transfer(transfer);
}

static void run_bridge(void)
{
	pthread_t usb_thread, tunnel_thread;
	connected = true;
	arp_reply_needed = false;
	receive_errors = idle_count = 0;
	for (int i = 0; i < SEND_TRANSFERS; ++i)
		idle[idle_count++] = sends[i] = new_transfer(out_endpoint, PACKET_BUFFER, send_done, 1000);
	for (int i = 0; i < RECEIVE_TRANSFERS; ++i) {
		receives[i] = new_transfer(in_endpoint, (int)receive_size, receive_done, 0);
		++in_flight;
		if (libusb_submit_transfer(receives[i]) != 0) {
			--in_flight;
			connected = false;
		}
	}
	if (pthread_create(&usb_thread, NULL, handle_usb, NULL) != 0 ||
	    pthread_create(&tunnel_thread, NULL, read_tunnel, NULL) != 0) abort();
	send_arp(1, NULL, goggles_ip);

	unsigned long long last = received_bytes;
	for (int tick = 1; connected && !quit; ++tick) {
		usleep(100000);
		pthread_mutex_lock(&lock);
		const bool reply = arp_reply_needed;
		uint8_t mac[6];
		memcpy(mac, goggles_mac, 6);
		arp_reply_needed = false;
		pthread_mutex_unlock(&lock);
		if (reply) send_arp(2, mac, goggles_ip);
		if (tick % 50 == 0) {
			const unsigned long long now = received_bytes;
			if (now != last) printf("Receiving %.1f Mbps\n", (double)(now - last) * 8 / 5e6);
			last = now;
		}
	}

	link_lost();
	for (int i = 0; i < RECEIVE_TRANSFERS; ++i) libusb_cancel_transfer(receives[i]);
	for (int i = 0; i < SEND_TRANSFERS; ++i) libusb_cancel_transfer(sends[i]);
	pthread_join(tunnel_thread, NULL);
	pthread_join(usb_thread, NULL);
	for (int i = 0; i < RECEIVE_TRANSFERS; ++i) free_transfer(receives[i]);
	for (int i = 0; i < SEND_TRANSFERS; ++i) free_transfer(sends[i]);
	libusb_release_interface(device, CONTROL_INTERFACE);
	libusb_release_interface(device, DATA_INTERFACE);
	libusb_close(device);
}

static void on_signal(int number)
{
	(void)number;
	quit = true;
}

int main(void)
{
	char name[32] = "";
	setvbuf(stdout, NULL, _IOLBF, 0);
#ifndef VISOR_BRIDGE_TEST
	if (geteuid() != 0) {
		fprintf(stderr, "Administrator rights are needed. Run: sudo ./visor-usb-bridge\n");
		return 1;
	}
#endif
	signal(SIGINT, on_signal);
	signal(SIGTERM, on_signal);
	signal(SIGHUP, on_signal);
	if (libusb_init(&usb) != 0) {
		fprintf(stderr, "Could not start libusb.\n");
		return 1;
	}
	if (!open_tunnel(name, sizeof name)) {
		fprintf(stderr, "Could not create the network interface: %s\n", strerror(errno));
		return 1;
	}
	while (!quit) {
		if (!open_goggles()) {
			for (int i = 0; i < 10 && !quit; ++i) usleep(100000);
			continue;
		}
		report(NULL);
		printf("Connected. The goggles are at 192.168.60.2 (%s). Keep this window open; press Ctrl+C to stop.\n", name);
		run_bridge();
		if (!quit) printf("The goggles were disconnected.\n");
	}
	close(tunnel);
	libusb_exit(usb);
	printf("Stopped.\n");
	return 0;
}
