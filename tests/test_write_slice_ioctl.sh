insmod /share/ouichefs.ko
mount /dev/sdc /ouichefs
gcc -o /root/test_write_slice_ioctl /share/test_write_slice_ioctl.c
/root/test_write_slice_ioctl
