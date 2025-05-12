# Pré-requis

- QEMU-KVM
- GDB

# Création du noyau et des images disques

Lancer `setup_project.sh` pour télécharger, configurer et compiler le noyau Linux. Elle permet aussi de créer les images `myHome.img` pour la racine et `yesfsir.img` qui sera utilisé pour ouichefs.

`setup_project.sh`
```sh
wget wget https://cdn.kernel.org/pub/linux/kernel/v6.x/linux-6.5.7.tar.xz
wget https://cdn.kernel.org/pub/linux/kernel/v6.x/linux-6.5.7.tar.sign
unxz ./linux-6.5.7.tar.xz
gpg2 --verify ./linux-6.5.7.tar.sign
tar -xf linux-6.5.7.tar

cp ./.config ./linux-6.5.7/.config

cd ./linux-6.5.7
make -j $(( $(nproc) * 2))
cd ../

dd if=/dev/zero of=./myHome.img bs=1M count=50
mkfs.ext4 ./myHome.img
tune2fs -O ^orphan_file ./myHome.img
e2fsck -f ./myHome.img

cd ./mkfs
make img IMG=../yesfsir.img IMGSIZE=100
cd ../

mkdir share
```

## Configurations du noyau

-> local versions (chefouis)

# Pour utiliser ouichefs
Dans la VM il faut insérer le module de ouichefs et de monté le disque de ouichefs.
```sh
mount /dev/sdc /ouichefs
```
