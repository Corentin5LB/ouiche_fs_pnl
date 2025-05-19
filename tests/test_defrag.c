#include <unistd.h>
#include <fcntl.h>
#include <sys/ioctl.h>

#define DISPLAY_BLOCK _IO(0x88, 'B')
#define DISPLAY_FILE _IO(0x88, 'F')
#define DEFRAG_FILE _IO(0x88, 'D')

int main() {
	int f = open("/ouichefs/test_file", O_WRONLY);
        int h = open("/ouichefs/test_file3", O_WRONLY);
        ioctl(f,DEFRAG_FILE);
        ioctl(h,DEFRAG_FILE);
        ioctl(f,DISPLAY_BLOCK);
        ioctl(h,DISPLAY_BLOCK);
        close(f);
        close(h);
	return 0;
}
