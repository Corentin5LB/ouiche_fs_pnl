/* Fichier de test: scenario 1



*/

#include <unistd.h>
#include <fcntl.h>
#include <sys/ioctl.h>

#define DISPLAY_BLOCK _IO(0x88, 'B')
#define DISPLAY_FILE _IO(0x88, 'F')

#define STRSIX  "Tout a coup Guillaume dit : 'help', on le comprend, il fait PNL."
#define STRSEPT "Mon involonte a travailler n'a d'égal que mon desir de dormir, contexte bien importun si vous comptez sur moi pour valider l'UE."
#define STRHUIT "As the file system is used, external fragmentation will naturally occur, leading to an increase in the number of partially filled blocks. To address this, you will implement a defragmentation algorithm designed to consolidate files into fewer blocks used.\n"
#define STRDOUZ "Lorem ipsum dolor sit amet, consectetur adipiscing elit. Duis dapibus hendrerit nunc, a porta lorem porta id. Nam fermentum tincidunt orci ut vulputate. Sed a ultrices sapien. Fusce eget eros laoreet, facilisis nunc vel, laoreet justo. Mauris ac velit vitae urna porta volutpat quis a turpis. Suspendisse risus augue, convallis at aliquet a, hendrerit ac lorem. Vivamus malesuada, est in blandit consectetur, sapien augue dapibus tellus, ac luctus augue sem sit amet justo. Fusce fringilla efficitur semper. Sed auctor erat quam, non elementum massa placerat a. In euismod aliquet ex, in malesuada tortor ornare et. Proin condimentum posuere magna, vitae varius eros euismod in. Quisque euismod suscipit tellus nec euismod. Maecenas libero nunc, volutpat eget mollis ut, tincidunt quis urna. Integer semper purus ac nunc hendrerit ornare. Phasellus porta lacinia dui a malesuada. Sed et magna non mauris viverra ornare. Vivamus lobortis dolor sit amet mauris hendrerit, ut accumsan mauris condimentum. Aenean eu sem ac tellus porta gravida. Aenean sodales ante purus, et sollicitudin risus feugiat a. In hac habitasse platea dictumst. Nullam auctor nulla sed velit efficitur, id suscipit ante euismod. Fusce nec lacus eu nisi vestibulum convallis ut non tellus. Curabitur at lacinia enim. Donec ultrices molestie turpis, at elementum tellus fringilla vel. Suspendisse viverra sodales ligula, id consequat orci blandit ut. Cras et placerat diam. Aenean condimentum dapibus lobortis. Mauris ullamcorper varius posuere. Mauris sit amet facilisis eros. In sed mi placerat lorem aliquet tempus. Quisque ante justo, maximus non orci sed, interdum vestibulum nisl. Donec tincidunt ante in risus auctor, eget laoreet metus tempor. Nulla commodo risus ut nunc volutpat maximus. Aenean fermentum sapien non convallis posuere. Nullam id maximus ligula. Vestibulum malesuada purus sed urna vestibulum pellentesque. Suspendisse nec feugiat neque. Donec non lacus augue. Pellentesque euismod dignissim felis, vitae ultrices eros dapibus non. Quisque semper non ipsum ut malesuada. Curabitur a placerat leo. Maecenas consectetur porta risus, et porta arcu malesuada pellentesque. Praesent pulvinar nisi volutpat massa euismod finibus. In hac habitasse platea dictumst. Ut id eleifend nisl. Nunc lobortis velit ac risus cursus vehicula. Donec non enim sodales, vestibulum est at, faucibus sem. Suspendisse potenti. Praesent malesuada dolor eget facilisis ultricies. Nulla convallis, risus vitae maximus mollis, diam justo posuere felis, finibus aliquam elit neque sit amet ipsum. Sed sed pulvinar diam, quis commodo leo. Suspendisse lobortis aliquet erat. Donec elementum ligula vitae orci elementum ultricies nec nec augue. Phasellus ornare sit amet sem eu sodales. Donec leo quam, porttitor nec leo id, fringilla sollicitudin mauris.\n\nPraesent dapibus orci diam, ut aliquam odio tristique aliquam. Suspendisse vitae consequat lorem, nec tristique lacus. Curabitur dapibus interdum luctus. Donec semper nibh ac tortor rhoncus volutpat eget vitae felis. Morbi cursus, urna tempor finibus eleifend, nisi ipsum bibendum nulla, at porttitor nulla tellus ac ante. Donec elit dui, convallis id mattis vitae, euismod eu eros. Vivamus vestibulum massa id ultrices malesuada. Quisque justo lorem, interdum feugiat diam quis, malesuada hendrerit ante. Suspendisse eget dapibus nisi. Integer lectus ante, egestas eu arcu id, fringilla eleifend felis. Fusce consequat malesuada eleifend. Ut tristique odio sapien, sed placerat ligula imperdiet vel. Pellentesque ante lectus, molestie nec dictum a, vehicula eget diam. Donec rhoncus vitae ante ut egestas. Fusce erat nulla, sagittis non aliquet ac, consequat at dolor. Pellentesque laoreet justo et dui elementum efficitur. Orci varius natoque penatibus et magnis dis parturient montes, nascetur ridiculus mus. Integer pretium pretium est eu tincidunt. Morbi dolor risus, tincidunt luctus odio ut, aliquam dignissim leo. Etiam ultricies, nibh vitae interdum faucibus, nibh lacus viverra justo, vel facilisis orci leo ac turpis. In vehicula volutpat nisl, eu vehicula venici."
int main(){
        int f = open("/ouichefs/test_file", O_WRONLY | O_CREAT);
        int g = open("/ouichefs/test_file2", O_WRONLY | O_CREAT);
        int h = open("/ouichefs/test_file3", O_WRONLY | O_CREAT);
        write(f, "Hello SLICE 1\n", 15);
        write(g, "Hello SLICE 2\n", 15);
        
        write(g, STRSIX, 64);
        write(f, STRSEPT, 128);
        write(g, STRHUIT, 256);
        write(g, STRHUIT, 256);
        write(f, STRHUIT, 256);
        write(g, STRDOUZ, 4096);

        write(h, "Hello SLICE 3\n", 15);
        write(h, STRSEPT, 128);

        if(ioctl(f,DISPLAY_BLOCK) != 0)
                return 2;
        if(ioctl(h,DISPLAY_BLOCK) != 0)
                return 2;

        close(g);

        unlink("/ouichefs/test_file2");
        ioctl(f,DISPLAY_BLOCK);
        ioctl(h,DISPLAY_BLOCK);

        write(h, STRHUIT, 256);
        ioctl(f,DISPLAY_BLOCK);
        ioctl(h,DISPLAY_BLOCK);
        close(f);
        close(h);
        return 0;
}
