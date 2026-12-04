#!/bin/sh
if [ "$EXIT_STATUS" = "42" ]; then
    sync
    exec /bin/systemctl poweroff --no-block
fi
