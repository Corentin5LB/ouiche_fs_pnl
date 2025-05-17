#include <unistd.h>
#include <fcntl.h>

int main(){
        int f = open("/ouichefs/test_file", O_WRONLY);
        if (write(f, "Hello World!\n", 13) == -1) {
                return 1;
        }
        if (ftruncate(f, 8) == -1) {
                return 1;
        }
        close(f);
        return 0;
}