#!/bin/bash

insmod /share/ouichefs.ko
cd /
mkdir ouichefs
mount /dev/sdc /ouichefs
cd /ouichefs
touch test_file
gcc -Wall -c /share/test_3_read.c -o /root/test_3_read.o
gcc -o /root/test_3_read /root/test_3_read.o
/root/test_3_read
cat test_file
