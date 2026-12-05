#include <pthread.h>
#include <semaphore.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <gpiod.h>
#include "sys_state.h"
#include "atmosphere.h"
#include "buzzer.h"
#include "pir.h"
#include "light.h"
#include "rfid.h"
#include "button_pow_off.h"
#include "button_res.h"
#include "hardware_config.h"
#include "spi_config.h"
#include "sensors_sysfs.h"
#include "pwm_config.h"
#include "event_queue.h"
#include "logger.h"
#include <signal.h>

int curr_state = STATE_IDLE;
atomic_bool is_run = 1;
atomic_bool poweroff_requested = 0;

pthread_mutex_t sys_mut = PTHREAD_MUTEX_INITIALIZER;
pthread_cond_t sys_sig = PTHREAD_COND_INITIALIZER;
sem_t sem_rfid;

static int start_thread(pthread_t *tid, void *(*func)(void *), void *arg,
                        const char *name, int *started) {
    int rc = pthread_create(tid, NULL, func, arg);
    if (rc != 0) {
        fprintf(stderr, "ERROR: Failed to start %s thread: %s\n", name, strerror(rc));
        log_event("ERROR", name);
        return -1;
    }
    *started = 1;
    return 0;
}

static void cleanup_resources(struct gpio_param *hw, struct pwm_param *pwm,
                              int pwm_initialized, struct sensors_param *sensors,
                              int spi_fd, int sem_initialized, int logger_initialized) {
    if (pwm_initialized && pwm_close(pwm) < 0) {
        fprintf(stderr, "ERROR: PWM closing failed\n");
    }

    gpio_resources_close(hw);

    if (hw->chip != NULL) {
        gpiod_chip_close(hw->chip);
        hw->chip = NULL;
    }

    if (sensors_close(sensors) < 0) {
        fprintf(stderr, "ERROR: Sensors closing failed\n");
    }

    if (spi_fd >= 0 && close(spi_fd) < 0) {
        perror("SPI close");
    }
    if (sem_initialized && sem_destroy(&sem_rfid) < 0) {
        perror("Semaphore destruction");
    }

    if (logger_initialized) {
        log_event("EXIT", "Home security daemon stopped");
        if (logger_close() != 0) {
            fprintf(stderr, "ERROR: Logger close failed\n");
        }
    }
}
/* у signal handler дозволені лише async-signal-safe операції:
 * запис в atomic_bool та sem_post(). решту main() розбудить після завершення виробників */
static void handle_signal(int sig) {
    (void)sig;
    is_run = 0;
    sem_post(&sem_rfid);
}

int main(void) {
    int ret = 0;
    int spi_fd = -1;
    
struct sensors_param sensors = {
    .temp_fd = -1,
    .hum_fd = -1,
    .co2_fd = -1,
    .voc_fd = -1
};

    int sem_initialized = 0;
    int pwm_initialized = 0;
    int logger_initialized = 0;

    struct gpio_param hw = {0};
    struct pwm_param pwm = {
        .enable_fd = -1,
        .period_fd = -1,
        .duty_cycle_fd = -1
    };

    struct light_param light_args = {
        .hw = &hw,
        .pwm = &pwm
    };

    pthread_t event_loop, rfid, light, pir, buzzer;
    pthread_t atmosphere, button_pow_off, button_res;

    int event_started = 0, rfid_started = 0, light_started = 0, pir_started = 0;
    int buzzer_started = 0, atmosphere_started = 0;
    int button_pow_off_started = 0, button_res_started = 0;

if (logger_init("/var/log/home-security/security.log") != 0) {
        fprintf(stderr, "ERROR: Logger initialization failed\n");
        return -1;
    }
    logger_initialized = 1;
    log_event("INIT", "Home security daemon starting");

    if (sem_init(&sem_rfid, 0, 0) < 0) {
        perror("Semaphore initialization");
        cleanup_resources(&hw, &pwm, pwm_initialized, &sensors, spi_fd, sem_initialized, logger_initialized);
        return -1;
    }
    sem_initialized = 1;

struct sigaction sa = {0};
sa.sa_handler = handle_signal;
sigemptyset(&sa.sa_mask);
/* перехопити SIGINT (Ctrl+C) і SIGTERM (зупинка через systemd) для коректного завершення */
if (sigaction(SIGINT, &sa, NULL) < 0 || sigaction(SIGTERM, &sa, NULL) < 0) {
    perror("Signal handler initialization");
    cleanup_resources(&hw, &pwm, pwm_initialized, &sensors, spi_fd, sem_initialized, logger_initialized);
    return -1;
}

    spi_fd = spi_init();
    if (spi_fd < 0) {
        fprintf(stderr, "ERROR: SPI initialization failed\n");
        cleanup_resources(&hw, &pwm, pwm_initialized, &sensors, spi_fd, sem_initialized, logger_initialized);
        return -1;
    }
    /* до 10 спроб з інтервалом 1 с: під час завантаження системи драйвери I2C/sysfs можуть з'явитися із затримкою */
int tries = 0;
while (sensors_open(&sensors) < 0) {
    if (++tries >= 10) {
        fprintf(stderr, "ERROR: Sensors initialization failed\n");
        cleanup_resources(&hw, &pwm, pwm_initialized, &sensors, spi_fd, sem_initialized, logger_initialized);
        return -1;
    }
    sleep(1);
}

    hw.chip = gpio_init();
    if (hw.chip == NULL) {
        fprintf(stderr, "ERROR: GPIO chip initialization failed\n");
        cleanup_resources(&hw, &pwm, pwm_initialized, &sensors, spi_fd, sem_initialized, logger_initialized);
        return -1;
    }

    hw.pir = pir_init(hw.chip);
    hw.yellow_led = yellow_led_init(hw.chip);
    hw.green_led = green_led_init(hw.chip);
    hw.buzzer = buzzer_init(hw.chip);
    hw.button_res = button_res_init(hw.chip);
    hw.button_pow_off = button_pow_off_init(hw.chip);

    if (pwm_init(&pwm) < 0) {
        fprintf(stderr, "ERROR: PWM initialization failed\n");
        cleanup_resources(&hw, &pwm, pwm_initialized, &sensors, spi_fd, sem_initialized, logger_initialized);
        return -1;
    }
    pwm_initialized = 1;

/* спочатку запускати споживач подій та вихідну індикацію, а потім виробників,
 * щоб жодна початкова подія від датчиків не була пропущена */
    if (start_thread(&event_loop, event_loop_thread, NULL, "event_loop", &event_started) != 0 ||
        start_thread(&light, light_thread, &light_args, "light", &light_started) != 0 ||
        start_thread(&buzzer, buzzer_thread, &hw, "buzzer", &buzzer_started) != 0 ||
        start_thread(&pir, pir_thread, &hw, "pir", &pir_started) != 0 ||
        start_thread(&rfid, rfid_thread, &spi_fd, "rfid", &rfid_started) != 0 ||
start_thread(&atmosphere, atmosphere_thread, &sensors, "atmosphere", &atmosphere_started) !=0 ||
        start_thread(&button_pow_off, button_pow_off_thread, &hw, "button_pow_off", &button_pow_off_started) != 0 ||
        start_thread(&button_res, button_res_thread, &hw, "button_res", &button_res_started) != 0) {
/* якщо хоча б один потік не стартував, сигналізувати зупинку і будимо вже запущені потоки перед join */
        is_run = 0;
        pthread_mutex_lock(&sys_mut);
        pthread_cond_broadcast(&sys_sig);
        pthread_mutex_unlock(&sys_mut);
        sem_post(&sem_rfid);
        event_queue_stop();
        ret = -1;
    }
/* фаза 1: чекати завершення всіх потоків-виробників, щоб у чергу більше не надходили події */
    if (pir_started)            pthread_join(pir, NULL);
    if (rfid_started)           pthread_join(rfid, NULL);
    if (atmosphere_started)     pthread_join(atmosphere, NULL);
    if (button_pow_off_started) pthread_join(button_pow_off, NULL);
    if (button_res_started)     pthread_join(button_res, NULL);
/* фаза 2: коли виробники зупинені, будити і завершити цикл обробки подій */
    if (event_started) {
        if (event_queue_stop() != 0) {
            fprintf(stderr, "ERROR: Failed to stop event queue\n");
        }
        pthread_join(event_loop, NULL);
    }
/* фаза 3: будити потоки індикації (світлофор і зумер), щоб вони гарантовано вимкнули виходи і завершилися */
    pthread_mutex_lock(&sys_mut);
    pthread_cond_broadcast(&sys_sig);
    pthread_mutex_unlock(&sys_mut);

    if (light_started)  pthread_join(light, NULL);
    if (buzzer_started) pthread_join(buzzer, NULL);
/* ініціювати вимкнення лише за запитом кнопки та без помилок запуску;
 * окремий код виходу дає systemd змогу виконати poweroff замість виклику напряму з демона */
    int do_off = poweroff_requested && (ret == 0);

    if (do_off) {
        log_event("POWEROFF", "Shutdown requested by button");
    }

    cleanup_resources(&hw, &pwm, pwm_initialized, &sensors, spi_fd, sem_initialized, logger_initialized);

    if (do_off) {
        return EXIT_POWEROFF;
    }

    return ret;
    }

