//
// Created by karel on 05.08.2025.
//
#include <stdio.h>
#include <pigpio.h>
#include <stdint.h>
#include <time.h>
#include <signal.h>
#include <stdlib.h>



#define D0_PIN 17
#define D1_PIN 27
#define TIMEOUT_US 3000

volatile uint64_t wg_data = 0;
volatile int wg_bits = 0;
volatile uint64_t last_time_us = 0;

volatile uint8_t keep_running = 1;

char kb_pin[10];
char kb_pin_indx = 0;



void handle_signal(int signum) {
    printf("\nCaught signal %d, cleaning up...\n", signum);
    keep_running = 0;
}
static inline uint64_t get_time_us() {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC_RAW, &ts);
    return (ts.tv_sec * 1000000ULL + ts.tv_nsec / 1000);
}

static inline void reset_if_timeout(uint64_t now) {
    if ((now - last_time_us) > TIMEOUT_US) {
        wg_data = 0;
        wg_bits = 0;
    }
    last_time_us = now;
}

// Convert a nibble (4 bits) to a hex character
static inline char itoh(char v) {
    return (v < 10) ? ('0' + v) : ('A' + (v - 10));
}

// Callback for D0 pin
void d0_callback(int gpio, int level, uint32_t tick) {
    if (level != 0) return;
    uint64_t now = get_time_us();
    reset_if_timeout(now);
    wg_data <<= 1;
    wg_bits++;
}
// Callback for D1 pin
void d1_callback(int gpio, int level, uint32_t tick) {
    if (level != 0) return;
    uint64_t now = get_time_us();
    reset_if_timeout(now);
    wg_data = (wg_data << 1) | 1;
    wg_bits++;
}


int main() {

    if (gpioInitialise() < 0) {
        fprintf(stderr, "pigpio init failed\n");
        return 1;
    }
// Set up GPIO pins for D0 and D1
    gpioSetMode(D0_PIN, PI_INPUT);
    gpioSetMode(D1_PIN, PI_INPUT);
    gpioSetPullUpDown(D0_PIN, PI_PUD_UP);
    gpioSetPullUpDown(D1_PIN, PI_PUD_UP);

    gpioSetAlertFunc(D0_PIN, d0_callback);
    gpioSetAlertFunc(D1_PIN, d1_callback);

    signal(SIGINT, handle_signal);   // Handle Ctrl+C
    signal(SIGTERM, handle_signal);  // Handle `kill`

    printf("Wiegand reader started...\n");

while (keep_running) {
    gpioDelay(500); // 500 µs
    uint64_t now = get_time_us();

    if (wg_bits > 0 && (now - last_time_us) > TIMEOUT_US) {
        // --- Declare all variables first (C11 style) ---
        char buffer[128] = {0};     // Output message buffer
        int len = 0;                // Message length tracker
        uint64_t w = wg_data;       // Copy of Wiegand data
        uint64_t temp = 0;          // For parity checks
        uint8_t key = 0;                // Keypad key (4-bit)
        char csm = 0;               // XOR checksum
        char sumh = 0;              // Used for parity checking
        char shift = 0;             // Byte shift offset
        int bytes = 0;              // Byte count (26-bit = 3, 34-bit = 4)
        char v = 0;                 // Byte extracted from data
        int half = 0;               // Half bit length

        //printf("Got %d bits: 0x%0*llX\n", wg_bits, (wg_bits + 3) / 4, (unsigned long long)wg_data);

        switch (wg_bits) {
            case 4:
                key = wg_data & 0xF;
                if (key == 10) {
                    kb_pin_indx = 0;
                    break;
                }
                if (key == 11) {
                    len = sprintf(buffer, "\x02""0106");
                    for (int i = 0; i < kb_pin_indx; i++) {
                        buffer[len++] = kb_pin[i];
                    }
                    buffer[len++] = '#';
                    len += sprintf(buffer + len, "\r\n\x03");
                    buffer[len] = '\0';
                    printf("%s", buffer);
                    kb_pin_indx = 0;
                    break;
                }
                if (kb_pin_indx < (int)sizeof(kb_pin)) {
                    kb_pin[kb_pin_indx++] = itoh(key);
                }
                break;

            case 26:
            case 34:
                half = wg_bits >> 1;
                temp = wg_data;

                for (int i = 0; i < half; i++) {
                    if (temp & 1) sumh++;
                    temp >>= 1;
                }
                if ((sumh & 1) == 0) break;

                sumh = 0;
                for (int i = 0; i < half; i++) {
                    if (temp & 1) sumh++;
                    temp >>= 1;
                }
                if ((sumh & 1) == 1) break;

                wg_data >>= 1;

                len = sprintf(buffer, "\x02""01");
                csm = 0x01;
                shift = (wg_bits == 34) ? 24 : 16;
                bytes = (wg_bits == 34) ? 4 : 3;

                if (bytes == 3) {
                    len += sprintf(buffer + len, "06");
                    csm ^= 0x06;
                }

                for (int i = 0; i < bytes; i++) {
                    v = (wg_data >> (shift - i * 8)) & 0xFF;
                    buffer[len++] = itoh(v >> 4);
                    buffer[len++] = itoh(v & 0xF);
                    csm ^= v;
                }

                buffer[len++] = itoh(csm >> 4);
                buffer[len++] = itoh(csm & 0xF);
                len += sprintf(buffer + len, "\r\n\x03");
                buffer[len] = '\0';
                printf("%s", buffer);
                break;

            case 35:
                wg_data >>= 1;
                len = sprintf(buffer, "\x02""0106");
                csm = 0x01 ^ 0x06;

                for (int i = 0; i < 8; i++) {
                    v = (wg_data >> 28) & 0xF;
                    buffer[len++] = itoh(v);
                    wg_data <<= 4;
                }

                buffer[len++] = itoh(csm >> 4);
                buffer[len++] = itoh(csm & 0xF);
                len += sprintf(buffer + len, "\r\n\x03");
                buffer[len] = '\0';
                printf("%s", buffer);
                break;

            default:
                // Ignore unknown bit lengths
                break;
        }

        // Reset buffer for next capture
        wg_data = 0;
        wg_bits = 0;
    }
}

    gpioTerminate();
    printf("Exiting program.\n");
    return 0;

}

