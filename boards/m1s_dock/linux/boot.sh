#!/bin/sh
if [ "$1" = sysinit ]; then
    /etc/init.d/rcS 2>&1 | /usr/bin/tee /dev/tty1
    exit $?
fi

# Let the completed boot messages remain visible briefly before drawing.
printf '<6>aquarium: starting in 3 seconds\n' >/dev/kmsg
sleep 3
exec /aquarium
