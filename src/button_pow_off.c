#include <gpiod.h>
#include <stddef.h>
#include <unistd.h>
#include <stdio.h>
#include "sys_state.h"
#include "hardware_config.h"
#include "button_pow_off.h"
#include "event_queue.h"
#include "logger.h"

void *button_pow_off_thread(void *arg) {
    struct gpio_param *hw = arg;

    if (hw == NULL) {
        if (log_event("ERROR", "Button POW_OFF thread: NULL argument") != 0) {
            fprintf(stderr, "Logger write error in button_pow_off_thread\n");
        }
        return NULL;
    }

    struct gpiod_edge_event_buffer *event_buf = gpiod_edge_event_buffer_new(1);
    if (event_buf == NULL) {
        perror("Failed to create edge event buffer");
        if (log_event("ERROR", "Button POW_OFF: failed to create edge event buffer") != 0) {
            fprintf(stderr, "Logger write error in button_pow_off_thread\n");
        }
        if (event_queue_push(EVENT_HW_ERROR, 0) != 0) {
            fprintf(stderr, "Button POW_OFF: failed to push EVENT_HW_ERROR\n");
        }
        return NULL;
    }

    while (is_run) {
    /* таймаут 1 с, щоб потік регулярно перевіряв is_run і міг коректно завершитися */
        int ret = gpiod_line_request_wait_edge_events(hw->button_pow_off, 1000000000);

        if (!is_run) {
            break;
        }

        if (ret < 0) {
            perror("Button POW_OFF event wait error");
            if (log_event("ERROR", "Button POW_OFF: event wait error") != 0) {
                fprintf(stderr, "Logger write error on POW_OFF wait\n");
            }
            if (event_queue_push(EVENT_HW_ERROR, 0) != 0) {
                fprintf(stderr, "Button POW_OFF: failed to push EVENT_HW_ERROR\n");
            }
            break;
        }

        if (ret > 0) {
            int events = gpiod_line_request_read_edge_events(hw->button_pow_off, event_buf, 1);

            if (events < 0) {
                perror("Button POW_OFF event read error");
                if (log_event("ERROR", "Button POW_OFF: event read error") != 0) {
                    fprintf(stderr, "Logger write error on POW_OFF read\n");
                }
                if (event_queue_push(EVENT_HW_ERROR, 0) != 0) {
                    fprintf(stderr, "Button POW_OFF: failed to push EVENT_HW_ERROR\n");
                }
                break;
            }

            if (events > 0) {
            /* пауза 50 мс для усунення брязкоту контактів */
                usleep(50000);

                if (event_queue_push(EVENT_BTN_POWEROFF, 0) != 0) {
                    fprintf(stderr, "Button POW_OFF: failed to push EVENT_BTN_POWEROFF\n");
                }
                /* одноразова подія вимкнення */
                break;
            }
        }
    }

    gpiod_edge_event_buffer_free(event_buf);

    return NULL;
}

