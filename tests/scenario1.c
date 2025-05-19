/* First scenario
 * Write multiple slices intertwined for multiple files 
 * */
#include <unistd.h>
#include <fcntl.h>
#include <sys/ioctl.h>

#include "string_content.h"

#define DISPLAY_BLOCK _IO(0x88, 'B')
#define DISPLAY_FILE _IO(0x88, 'F')


int main() {
        int f = open("/ouichefs/test_file", O_WRONLY | O_CREAT);
        int g = open("/ouichefs/test_file2", O_WRONLY | O_CREAT);
        int h = open("/ouichefs/test_file3", O_WRONLY | O_CREAT);

        write(f, "Hello SLICE 1\n", 15);
        write(g, "Hello SLICE 2\n", 15);
        write(g, GUILL64);
        write(f, COCO128);
        write(h, "Hello SLICE 3\n", 15);
        write(h, PNL0256);
        write(f, COCO128);

        ioctl(f,DISPLAY_BLOCK);

        close(f);
        close(g);
        close(h);

        return 0;
}
