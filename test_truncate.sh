#!/bin/bash

insmod /share/ouichefs.ko
cd /
mkdir ouichefs
mount /dev/sdc /ouichefs
cd /ouichefs
rm test_truncate_file