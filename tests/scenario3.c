#include <unistd.h>
#include <fcntl.h>
#include <string.h>
#include <sys/ioctl.h>
 
#define DISPLAY_BLOCK _IO(0x88, 'B')
 
int main() {
        char content[3000];
        
        int f = open("/ouichefs/f", O_WRONLY | O_CREAT);
        int g = open("/ouichefs/g", O_WRONLY | O_CREAT);
        int h = open("/ouichefs/h", O_WRONLY | O_CREAT);

        memset(content, 'f', 3000);
        write(f, content, 3000);
        memset(content, 'g', 3000);
        write(g, content, 3000);
        write(h, "Hello SLICE 3\n", 15);

        ioctl(f,DISPLAY_BLOCK);
        ioctl(h,DISPLAY_BLOCK);

        close(f);
        close(g);
        unlink("/ouichefs/f");
        unlink("/ouichefs/g");

        f = open("/ouichefs/f", O_WRONLY | O_CREAT);
        write(f, "HELLO SLICE 1\n", 15);

        ioctl(f,DISPLAY_BLOCK);
        ioctl(h,DISPLAY_BLOCK);
        
        close(f);
        close(h);
        return 0;
} 