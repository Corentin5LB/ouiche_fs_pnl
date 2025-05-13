#!/bin/bash

insmod /share/ouichefs.ko
cd /
mkdir ouichefs
mount /dev/sdc /ouichefs
cd /ouichefs
rm test_file
echo "Hello World!" > test_file
cat test_file
