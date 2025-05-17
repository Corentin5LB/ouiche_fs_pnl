#!/bin/bash

insmod /share/ouichefs.ko
cd /
mkdir ouichefs
mount /dev/sdc /ouichefs
cd /ouichefs
touch test_file
gcc -Wall -c test_truncate.c
gcc -o test_truncate test_truncate.o
./test_2_read