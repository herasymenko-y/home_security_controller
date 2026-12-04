#ifndef SENSORS_SYSFS_H
#define SENSORS_SYSFS_H

#define HWMON_PATH "/sys/class/hwmon"
#define IIO_PATH "/sys/bus/iio/devices"
#define AHT_NAME "aht20"
#define ENS_NAME "ens160"

struct sensors_param {
    int temp_fd;
    int hum_fd;
    int co2_fd;
    int voc_fd;
    double co2_scale;
    double voc_scale;
};

struct sensors_data {
    double temperature;
    double humidity;
    double co2;
    double voc;
};

int sensors_open(struct sensors_param *sensors);
int sensors_close(struct sensors_param *sensors);
int sensors_read(const struct sensors_param *sensors, struct sensors_data *data);

#endif
