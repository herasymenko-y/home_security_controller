#!/bin/sh
CHIP=/sys/class/pwm/pwmchip0
CH=$CHIP/pwm1

[ -d "$CH" ] || echo 1 > "$CHIP/export"

i=0
while [ ! -e "$CH/enable" ] && [ $i -lt 20 ]; do
    sleep 0.1
    i=$((i + 1))
done

chgrp pwm "$CH/enable" "$CH/period" "$CH/duty_cycle"
chmod 0660 "$CH/enable" "$CH/period" "$CH/duty_cycle"
