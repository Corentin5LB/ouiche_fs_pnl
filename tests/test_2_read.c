#include <unistd.h>

int main(){
        int f = open("test_file", O_RDWR);
        off_t offset; // = ?

        if (lseek(f, , SEEK_CUR) == -1) {

        }
        return 0;
}