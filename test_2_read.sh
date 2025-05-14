#!/bin/bash

insmod /share/ouichefs.ko
cd /
mkdir ouichefs
mount /dev/sdc /ouichefs
cd /ouichefs
touch test_file
# compilation du fichier de test pour lseek
./test_2_read