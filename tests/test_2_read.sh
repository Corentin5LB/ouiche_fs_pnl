#!/bin/bash

insmod /share/ouichefs.ko
cd /
mkdir ouichefs
mount /dev/sdc /ouichefs
cd /ouichefs
touch test_file
gcc -Wall -c test_2_read.c
gcc -o test_2_read test_2_read.o
./test_2_read