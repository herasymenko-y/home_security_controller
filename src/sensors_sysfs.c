#include "sensors_sysfs.h"
#include <dirent.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

/* індекси в sysfs можуть змінюватися між перезавантаженнями, 
тому шукаємо за назвою драйвера */
static int find_device(const char *base, const char *prefix, const char *name,
                       char *out, size_t size) {
    DIR *dir = opendir(base);
    if (dir == NULL) {
        return -1;
    }

    struct dirent *entry;
    while ((entry = readdir(dir)) != NULL) {
        if (strncmp(entry->d_name, prefix, strlen(prefix)) != 0) {
            continue;
        }

        char path[512];
        char buf[64];
        snprintf(path, sizeof(path), "%s/%s/name", base, entry->d_name);

        int fd = open(path, O_RDONLY | O_CLOEXEC);
        if (fd < 0) {
            continue;
        }

        ssize_t len = read(fd, buf, sizeof(buf) - 1);
        close(fd);
        if (len <= 0) {
            continue;
        }

        buf[len] = '\0';
        buf[strcspn(buf, "\n")] = '\0';

        if (strcmp(buf, name) == 0) {
            snprintf(out, size, "%s/%s", base, entry->d_name);
            closedir(dir);
            return 0;
        }
    }

    closedir(dir);
    return -1;
}

static int open_attr(const char *dir, const char *file) {
    char path[600];
    snprintf(path, sizeof(path), "%s/%s", dir, file);
    return open(path, O_RDONLY | O_CLOEXEC);
}

static int read_attr(int fd, double *value) {
    char buf[64];
    C
/* читання зі зміщенням 0 змушує sysfs повернути свіже значення на відкритому fd без lseek() */
    ssize_t len = pread(fd, buf, sizeof(buf) - 1, 0);
    if (len <= 0) {
        return -1;
    }

    buf[len] = '\0';

    char *end = NULL;
    *value = strtod(buf, &end);
    if (end == buf) {
        return -1;
    }
    return 0;
}

static int read_scale(const char *dir, const char *file, double *value) {
    int fd = open_attr(dir, file);
    if (fd < 0) {
        return -1;
    }

    int ret = read_attr(fd, value);
    close(fd);
    return ret;
}

int sensors_open(struct sensors_param *sensors) {
    if (sensors == NULL) {
        return -1;
    }

    sensors->temp_fd = -1;
    sensors->hum_fd = -1;
    sensors->co2_fd = -1;
    sensors->voc_fd = -1;
    sensors->co2_scale = 1.0;
    sensors->voc_scale = 1.0;

    char hwmon[512];
    char iio[512];

    if (find_device(HWMON_PATH, "hwmon", AHT_NAME, hwmon, sizeof(hwmon)) < 0 ||
        find_device(IIO_PATH, "iio:device", ENS_NAME, iio, sizeof(iio)) < 0) {
        return -1;
    }

    sensors->temp_fd = open_attr(hwmon, "temp1_input");
    sensors->hum_fd = open_attr(hwmon, "humidity1_input");
    sensors->co2_fd = open_attr(iio, "in_concentration_co2_raw");
    sensors->voc_fd = open_attr(iio, "in_concentration_voc_raw");

    if (sensors->temp_fd < 0 || sensors->hum_fd < 0 ||
        sensors->co2_fd < 0 || sensors->voc_fd < 0 ||
        read_scale(iio, "in_concentration_co2_scale", &sensors->co2_scale) < 0 ||
        read_scale(iio, "in_concentration_voc_scale", &sensors->voc_scale) < 0) {
        sensors_close(sensors);
        return -1;
    }

    return 0;
}

int sensors_close(struct sensors_param *sensors) {
    if (sensors == NULL) {
        return -1;
    }

    int ret = 0;
    int *fds[4] = {&sensors->temp_fd, &sensors->hum_fd,
                   &sensors->co2_fd, &sensors->voc_fd};

    for (int i = 0; i < 4; i++) {
        if (*fds[i] >= 0 && close(*fds[i]) < 0) {
            ret = -1;
        }
        *fds[i] = -1;
    }

    return ret;
}

int sensors_read(const struct sensors_param *sensors, struct sensors_data *data) {
    if (sensors == NULL || data == NULL) {
        return -1;
    }

    double temp, hum, co2, voc;

    if (read_attr(sensors->temp_fd, &temp) < 0 ||
        read_attr(sensors->hum_fd, &hum) < 0 ||
        read_attr(sensors->co2_fd, &co2) < 0 ||
        read_attr(sensors->voc_fd, &voc) < 0) {
        return -1;
    }
/* температура передається в міліградусах C, а вологість — у міліпроцентах */
    data->temperature = temp / 1000.0;
    data->humidity = hum / 1000.0;
    /* сирі значення IIO драйвера ENS160 уже подаються в ppm та ppb */
    data->co2 = co2;
    data->voc = voc;
    return 0;
}
