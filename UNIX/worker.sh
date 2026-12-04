#!/bin/sh

IFS= read -r container_id < /proc/sys/kernel/random/uuid || exit 1
sequence=0
stopping=0

trap 'stopping=1' HUP INT TERM
exec 9>>.lock || exit 1

while [ "$stopping" -eq 0 ]; do
    sequence=$((sequence + 1))

    # Поиск свободного имени и запись файла под одной блокировкой.
    flock -x 9 || exit 1
    slot=1
    while :; do
        case "$slot" in
            ?)  file="00$slot" ;;
            ??) file="0$slot" ;;
            *)  file="$slot" ;;
        esac

        if [ ! -e "$file" ] && [ ! -L "$file" ]; then
            break
        fi
        slot=$((slot + 1))
    done

    if ! printf '%s %s\n' "$container_id" "$sequence" > "$file"; then
        rm -f "$file"
        exit 1
    fi
    flock -u 9 || exit 1

    if [ "$stopping" -eq 0 ]; then
        sleep 1
    fi

    # Во время поиска свободного имени набор занятых имён не меняется.
    flock -x 9 || exit 1
    rm -f "$file" || exit 1
    flock -u 9 || exit 1

    if [ "$stopping" -eq 0 ]; then
        sleep 1
    fi
done
