#! /bin/bash

# KDB="y"

# Fix the paths if necessary
HDA="-drive file=lkp-arch.img,format=raw"
HDB="-drive file=myHome.img,format=raw"
HDC="-drive file=yesfsir.img,format=raw"

SHARED="./share"
KERNEL=linux-6.5.7/arch/x86/boot/bzImage

if [ -z ${KDB} ]; then
    CMDLINE='root=/dev/sda1 rw console=ttyS0 kgdboc=ttyS1'
    KGDB=""
else
    CMDLINE='root=/dev/sda1 rw console=ttyS0 kgdboc=ttyS1 kgdbwait'
    KGDB="-serial mon:stdio -serial tcp::1234,server,nowait"
fi

FLAGS="--enable-kvm "
VIRTFS+=" --virtfs local,path=${SHARED},mount_tag=share,security_model=passthrough,id=share "


exec qemu-system-x86_64 ${FLAGS} \
	-m 2G -smp 2 \
     ${HDA} ${HDB} ${HDC} \
     ${VIRTFS} \
     ${KGDB} \
     -net user -net nic \
     -boot c -m 1G \
     -kernel "${KERNEL}" \
     -append "${CMDLINE}" \
     -nographic
