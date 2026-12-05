#!/bin/sh
if [ "$1" = sysinit ]; then
    /etc/init.d/rcS 2>&1 | /usr/bin/tee /dev/tty1
    exit $?
fi

exec /aquarium
