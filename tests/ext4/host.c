/* File-backed read-only adapter. Compile the actual ext2 and bcache sources. */
#include <compat.h>
#include <unistd.h>
#include <string.h>
#include <lib/fs.h>
#include "ext2_priv.h"
#include <fcntl.h>
ssize_t bio_read(bdev_t *d, void *p, off_t o, size_t n) {
    if (o < 0 || o > d->size || n > (uint64_t)(d->size-o)) return -1;
    ssize_t r=pread(d->fd,p,n,o); return r==(ssize_t)n?r:-1;
}
ssize_t bio_write(bdev_t *d, const void *p, off_t o, size_t n) {
    (void)d; (void)p; (void)o; (void)n; abort();
}
status_t fs_register_type(const char *n, const struct fs_api *a) {
    (void)n; (void)a; return 0;
}
_Static_assert(sizeof(struct ext2_super_block)==1024, "superblock layout");
_Static_assert(offsetof(struct ext2_super_block,s_desc_size)==0xfe, "descriptor size offset");
_Static_assert(offsetof(struct ext2_super_block,s_blocks_count_hi)==0x150, "64-bit block count offset");
int main(int argc, char **argv) {
    if (argc!=5) { fprintf(stderr,"usage: host image path output list-directory\n"); return 2; }
    bdev_t d={.fd=open(argv[1],O_RDONLY)};
    if(d.fd<0) return 2;
    d.size=lseek(d.fd,0,SEEK_END);
    fscookie *fs;
    if(ext2_mount(&d,&fs)<0) { fprintf(stderr,"mount rejected\n"); close(d.fd); return 3; }
    dircookie *dir;
    if(ext2_open_directory(fs,argv[4],&dir)<0) return 4;
    struct dirent ent;
    while(ext2_read_directory(dir,&ent)==0) printf("entry: %s\n",ent.name);
    ext2_close_directory(dir);
    filecookie *f;
    if(ext2_open_file(fs,argv[2],&f)<0) return 5;
    struct file_stat st;
    ext2_stat_file(f,&st);
    FILE *out=fopen(argv[3],"wb");
    if(!out) return 6;
    /* Deliberately use unaligned reads and partial first/last blocks. */
    uint8_t buf[65537];
    for(off_t offset=0;offset<st.size;) {
        size_t n=MIN(sizeof(buf)-1,(uint64_t)(st.size-offset));
        ssize_t got=ext2_read_file(f,buf+1,offset,n);
        if(got!=(ssize_t)n || fwrite(buf+1,1,n,out)!=n) return 7;
        offset+=n;
    }
    if(ext2_read_file(f,buf,st.size,1)!=0) return 8;
    /* Seek into every block to exercise partial-first-block handling. */
    for(off_t o=37;o<st.size;o+=4096) {
        size_t n=MIN(73,(uint64_t)(st.size-o));
        uint8_t expected[73];
        if(ext2_read_file(f,buf+1,o,n)!=(ssize_t)n) return 9;
        FILE *check=fopen(argv[3],"rb"); fflush(out);
        fseeko(check,o,SEEK_SET);
        if(fread(expected,1,n,check)!=n || memcmp(buf+1,expected,n)) return 10;
        fclose(check);
    }
    fclose(out); ext2_close_file(f); ext2_unmount(fs); close(d.fd);
    printf("read: %s (%lld bytes)\n",argv[2],(long long)st.size);
    return 0;
}
