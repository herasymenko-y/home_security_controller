#include "environment_check.h"
#include <stddef.h>

/* повертає 1, якщо перевищено хоча б один поріг небезпеки */
int environment_check_danger(const struct sensors_data *data) {
    if (data == NULL) {
        return 0;
    }

    int danger = 0;

    if (data->co2 >= DANGER_ECO2_LEVEL) {
        danger = 1;
    }

    if (data->voc >= DANGER_TVOC_LEVEL) {
        danger = 1;
    }

    if (data->temperature >= DANGER_TEMP_HIGH ||
        data->temperature <= DANGER_TEMP_LOW) {
        danger = 1;
    }

    return danger;
}
