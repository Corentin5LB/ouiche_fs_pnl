#include <unistd.h>
#include <fcntl.h>

int main(){
        int f = open("/ouichefs/test_file", O_WRONLY);
        if (write(f, "Hello block 1\n", 14) == -1) {
                return 1;
        }
        if (lseek(f, 3986, SEEK_CUR) == -1) {
                return 1;
        }
        if (write(f, "Hello block 2\n", 14) == -1) {
                return 1;
        }
        close(f);
        return 0;
}