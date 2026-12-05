#include <stdio.h>
#include <unistd.h>
#include "sys_state.h"
#include "atmosphere.h"
#include "sensors_sysfs.h"
#include "environment_check.h"
#include "event_queue.h"
#include "logger.h"
#include <time.h>

void *atmosphere_thread(void *arg) {
    if (arg == NULL) {
        if (log_event("ERROR", "Atmosphere thread: NULL argument") != 0) {
            fprintf(stderr, "Logger write error in atmosphere_thread\n");
        }
        return NULL;
    }

    struct sensors_param *sensors = (struct sensors_param *)arg;
    /* прапорець, проти спаму логами та подіями HW_ERROR при повторних збоях */
    int read_failed = 0;
    /* 0 забезпечує негайний запис ENV-логу після першого успішного зчитування */
    time_t last_report = 0;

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
            
                        time_t now = time(NULL);
            if (now - last_report >= REPORT_INTERVAL) {
                last_report = now;
                char msg[128];
                snprintf(msg, sizeof(msg), "T=%.1fC H=%.1f%% CO2=%.0fppm TVOC=%.0fppb",
                         data.temperature, data.humidity, data.co2, data.voc);
                if (log_event("ENV", msg) != 0) {
                    fprintf(stderr, "Logger write error on env report\n");
                }
            }

            int danger = environment_check_danger(&data);
            /* не додавати нову тривогу в чергу, якщо зупинка системи почалася під час ітерації */
            if (!is_run) {
                break;
            }
            if (danger) {
                            char alert[128];
                snprintf(alert, sizeof(alert), "Danger: T=%.1fC CO2=%.0fppm TVOC=%.0fppb",
                         data.temperature, data.co2, data.voc);
                log_event("ALERT", alert);
                if (event_queue_push(EVENT_ENV_ALERT, danger) != 0) {
                    fprintf(stderr, "Atmosphere: failed to push EVENT_ENV_ALERT\n");
                }
            }
        }
/* інтервал опитування для зниження навантаження */
        sleep(2);
    }

    return NULL;
}
