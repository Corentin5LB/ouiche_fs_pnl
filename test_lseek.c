#include <unistd.h>

int main(){
        int f = open("test_file", O_RDONLY);
        off_t offset; // = ?
        if (lseek(f, , SEEK_CUR) == -1) {

        }
        return 0;
}

// off_t lseek(int fd, off_t offset, int whence);