#!/bin/bash

wget wget https://cdn.kernel.org/pub/linux/kernel/v6.x/linux-6.5.7.tar.xz
wget https://cdn.kernel.org/pub/linux/kernel/v6.x/linux-6.5.7.tar.sign
unxz ./linux-6.5.7.tar.xz
gpg2 --verify ./linux-6.5.7.tar.sign
tar -xf linux-6.5.7.tar

cp ./.config ./linux-6.5.7/.config

cd ./linux-6.5.7
make -j $(( $(nproc) * 2))
cd ../

dd if=/dev/zero of=./myHome.img bs=1M count=50
mkfs.ext4 ./myHome.img
tune2fs -O ^orphan_file ./myHome.img
e2fsck -f ./myHome.img

cd ./mkfs
make img IMG=../yesfsir.img IMGSIZE=100
cd ../

mkdir share
