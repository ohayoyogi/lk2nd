#!/usr/bin/env python3
"""No mounts, loop devices or device access; all files live below output."""
import hashlib, pathlib, re, shutil, struct, subprocess, sys
out=pathlib.Path(sys.argv[1]).resolve(); out.mkdir(parents=True,exist_ok=True)
host=out/'host'
root=out/'fixture'; (root/'extlinux').mkdir(parents=True,exist_ok=True)
conf=b'default mainline\nlabel mainline\n linux /zImage-dtb\n initrd /initramfs.cpio.gz\n fdt /kyf31.dtb\n append console=tty0 lk2nd.pass-simplefb\n'
(root/'extlinux/extlinux.conf').write_bytes(conf)
# Deterministic, nonzero, 10 MiB payload (large enough for indirect legacy blocks).
payload=bytes((i%251)+1 for i in range(10*1024*1024))
(root/'zImage-dtb').write_bytes(payload)
sparse=bytearray(payload)
for i in range(4096,len(sparse),8192): sparse[i:i+4096]=bytes(4096)
(root/'fragmented').write_bytes(sparse)
(root/'unwritten').write_bytes(bytes(20*4096))
def run(*cmd,ok=True):
    p=subprocess.run([str(x) for x in cmd],stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True)
    if ok and p.returncode: raise RuntimeError(f'{cmd}: {p.returncode}\n{p.stdout}')
    return p
cases=[('android-nojournal',4096,'ext4','none,extent,filetype,ext_attr,resize_inode,uninit_bg,sparse_super,large_file'),
       ('android-journal',4096,'ext4','none,has_journal,extent,filetype,ext_attr,resize_inode,uninit_bg,sparse_super,large_file'),
       ('modern-4k',4096,'ext4',None),('modern-2k',2048,'ext4',None),('modern-1k',1024,'ext4',None),
       ('legacy',4096,'ext2','none,filetype,sparse_super,large_file')]
for name,bs,kind,features in cases:
    image=out/(name+'.img')
    with image.open('wb') as f: f.truncate(96*1024*1024)
    args=['mke2fs','-q','-F','-t',kind,'-b',bs,'-I',256,'-E','lazy_itable_init=0,lazy_journal_init=0']
    if features: args+=['-O',features]
    run(*args,image)
    commands=out/'debugfs.cmd'
    commands.write_text(f'mkdir /extlinux\nwrite {root}/extlinux/extlinux.conf /extlinux/extlinux.conf\nwrite {root}/zImage-dtb /zImage-dtb\nwrite {root}/fragmented /fragmented\nwrite {root}/unwritten /unwritten\nfallocate /unwritten 0 {20*4096//bs-1}\n')
    run('debugfs','-w','-f',commands,image)
    run('e2fsck','-f','-n',image)
    (out/(name+'-features.txt')).write_text(run('dumpe2fs','-h',image).stdout)
    stats=run('debugfs','-R','stat /fragmented',image).stdout
    (out/(name+'-extent.txt')).write_text(stats)
    if name in ('modern-1k','modern-2k'):
        assert '(ETB1)' in stats, 'fixture must exercise extent depth >= 2'
    elif kind=='ext4':
        assert '(ETB0)' in stats, 'fixture must exercise extent depth >= 1'
    for path in ['/extlinux/extlinux.conf','/zImage-dtb','/fragmented','/unwritten']:
        dest=out/'readback'
        p=run(host,image,path,dest,'/extlinux')
        assert 'entry: extlinux.conf' in p.stdout
        if path=='/extlinux/extlinux.conf':
            (out/(name+'-listing.txt')).write_text(p.stdout)
        expected=(root/path.lstrip('/')).read_bytes()
        actual=dest.read_bytes()
        assert actual==expected,(name,path)
        print(f'PASS {name} {path} {len(actual)} sha256={hashlib.sha256(actual).hexdigest()}',flush=True)
    # Unsupported/dirty layouts must fail mount, before reading any inode.
    for bit in [0x4,0x10,0x10000]:
        bad=out/'rejected.img'; shutil.copyfile(image,bad)
        with bad.open('r+b') as f:
            f.seek(1024+96); flags=struct.unpack('<I',f.read(4))[0]
            f.seek(1024+96); f.write(struct.pack('<I',flags|bit))
        assert run(host,bad,'/zImage-dtb',out/'bad-read','/extlinux',ok=False).returncode==3
    print(f'PASS {name} rejects journal-recovery/meta_bg/encryption',flush=True)
    if kind=='ext4':
        bad=out/'rejected.img'; shutil.copyfile(image,bad)
        imap=run('debugfs','-R','imap /zImage-dtb',image).stdout
        block,offset=re.search(r'located at block (\d+), offset (0x[0-9a-f]+)',imap).groups()
        inode_offset=int(block)*bs+int(offset,16)
        with bad.open('r+b') as f:
            f.seek(inode_offset+40);f.write(bytes(2)) # bad extent magic
        assert run(host,bad,'/zImage-dtb',out/'bad-read','/extlinux',ok=False).returncode==7
        print(f'PASS {name} malformed extent causes read error',flush=True)
    if name=='modern-4k':
        bad=out/'rejected.img'; shutil.copyfile(image,bad)
        with bad.open('r+b') as f:
            f.seek(1024+0x150);f.write(struct.pack('<I',1))
        assert run(host,bad,'/zImage-dtb',out/'bad-read','/extlinux',ok=False).returncode==3
        print('PASS refuses volume exceeding 32-bit block cache range',flush=True)
print('ALL PASS',flush=True)
