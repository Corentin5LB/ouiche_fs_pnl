#include <unistd.h>
#include <fcntl.h>
#include <sys/ioctl.h>

#define DISPLAY_BLOCK _IO(0x88, 'D')

int main() {
        int f = open("/ouichefs/test_file", O_WRONLY | O_CREAT);
        if (write(f, "Hello SLICE 1\n", 15) == -1) {
                return 1;
        }
        int g = open("/ouichefs/test_file2", O_WRONLY | O_CREAT);
        if (write(g, "Hello SLICE 2\n", 15) == -1) {
                return 1;
        }
        if (write(f, "abcdefghijklmnopqrstuvwxyzabcdefghijklmnopqrstuvwxyzabcdefghijklmnopqrstuvwxyzabcdefghijklmnopqrstuvwxyzabcdefghijklmnopqrstuvwxyzabcdefghijklmnopqrstuvwxyzabcdefghijklmnopqrstuvwxyzabcdefghijklmnopqrstuvwxyz",208) == -1) {
                return 1;
        }

        if(ioctl(f,DISPLAY_BLOCK) != 0)
                return 2;
        if(ioctl(g,DISPLAY_BLOCK) != 0)
                return 2;

        close(f);
        close(g);
        return 0;
}
