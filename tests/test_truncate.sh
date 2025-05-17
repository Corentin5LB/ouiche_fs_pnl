#!/bin/bash

insmod /share/ouichefs.ko
cd /
mkdir ouichefs
mount /dev/sdc /ouichefs
cd /ouichefs
touch test_file
gcc -Wall -c /share/test_truncate.c -o /root/test_truncate.o
gcc -o /root/test_truncate /root/test_truncate.o
/root/test_2_read
cat test_file