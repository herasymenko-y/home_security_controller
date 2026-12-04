#include <stdio.h>
#include <unistd.h>
#include "sys_state.h"
#include "atmosphere.h"
#include "sensors_sysfs.h"
#include "environment_check.h"
#include "event_queue.h"
#include "logger.h"

void *atmosphere_thread(void *arg) {
    if (arg == NULL) {
        if (log_event("ERROR", "Atmosphere thread: NULL argument") != 0) {
            fprintf(stderr, "Logger write error in atmosphere_thread\n");
        }
        return NULL;
    }

    struct sensors_param *sensors = (struct sensors_param *)arg;
    int read_failed = 0;

    while (is_run) {
        struct sensors_data data;

        if (sensors_read(sensors, &data) < 0) {
            if (!read_failed) {
                read_failed = 1;
                fprintf(stderr, "Atmosphere: sensors read failed\n");
                if (log_event("ERROR", "Failed to read sensors") != 0) {
                    fprintf(stderr, "Logger write error on sensors read\n");
                }
                if (event_queue_push(EVENT_HW_ERROR, 0) != 0) {
                    fprintf(stderr, "Atmosphere: failed to push EVENT_HW_ERROR\n");
                }
            }
        } else {
            read_failed = 0;

            int danger = environment_check_danger(&data);
            if (!is_run) {
                break;
            }
            if (danger) {
                if (event_queue_push(EVENT_ENV_ALERT, danger) != 0) {
                    fprintf(stderr, "Atmosphere: failed to push EVENT_ENV_ALERT\n");
                }
            }
        }

        sleep(2);
    }

    return NULL;
}
