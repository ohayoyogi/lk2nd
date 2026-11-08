#!/usr/bin/env python3
"""Verify the complete AVB1 signature including QCDT, using OpenSSL."""
import pathlib,struct,subprocess,sys,tempfile
img=pathlib.Path(sys.argv[1]).read_bytes()
h=struct.unpack_from('<8s10I',img)
page=h[8]
align=lambda n:(n+page-1)//page*page
length=page+sum(align(h[i]) for i in (1,3,5,9))
qcdt_offset=page+sum(align(h[i]) for i in (1,3,5))
qcdt=img[qcdt_offset:qcdt_offset+h[9]]
magic,version,count=struct.unpack_from('<4sII',qcdt)
assert magic==b'QCDT' and version==2
matches=[]
for i in range(count):
    platform,variant,subtype,soc,offset,size=struct.unpack_from('<6I',qcdt,12+i*24)
    if (platform,variant,subtype,soc)==(245,8,2,0):
        assert b'Kyocera Gratina 4G (KYF31)' in qcdt[offset:offset+size]
        matches.append(i)
assert matches, 'KYF31 hardware ID missing from QCDT'
print('KYF31 QCDT v2 hardware match: platform=245 variant=8 subtype=2 soc=0')
def tlv(data,pos):
    start=pos; tag=data[pos]; n=data[pos+1]; pos+=2
    if n&128:
        count=n&127; n=int.from_bytes(data[pos:pos+count],'big');pos+=count
    end=pos+n
    assert end<=len(data)
    return tag,data[start:end],data[pos:end],end
tag,full,body,end=tlv(img,length); assert tag==0x30 and end==len(img)
parts=[];pos=0
while pos<len(body):
    t,f,b,pos=tlv(body,pos);parts.append((t,f,b))
assert len(parts)==5 and parts[0][2]==b'\x01'
assert parts[3][0]==0x30 and parts[4][0]==4
_,_,target,pos=tlv(parts[3][2],0)
_,_,size,_=tlv(parts[3][2],pos)
assert target==b'/boot' and int.from_bytes(size,'big')==length
with tempfile.TemporaryDirectory() as tmp:
    d=pathlib.Path(tmp)
    (d/'cert').write_bytes(parts[1][1]);(d/'signature').write_bytes(parts[4][2]);(d/'signed').write_bytes(img[:length]+parts[3][1])
    pub=subprocess.check_output(['openssl','x509','-inform','DER','-in',str(d/'cert'),'-pubkey','-noout'])
    (d/'pub').write_bytes(pub)
    subprocess.run(['openssl','dgst','-sha256','-verify',str(d/'pub'),'-signature',str(d/'signature'),str(d/'signed')],check=True)
print(f'AVB1 /boot: verified {length} bytes including QCDT; total {len(img)} bytes')
