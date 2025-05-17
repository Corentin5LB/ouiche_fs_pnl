#!/bin/bash

insmod /share/ouichefs.ko
cd /
mkdir ouichefs
mount /dev/sdc /ouichefs
cd /ouichefs
touch test_file
gcc -Wall -c /share/test_2_read.c-o -o /root/test_2_read.o
gcc -o /root/test_2_read /root/test_2_read.o
/root/test_2_read
cat test_file