
import struct, sys, hashlib, os
p='dump/boot_a.img'
d=open(p,'rb').read(4096)
assert d[:8]==b'ANDROID!', d[:8]
f=struct.unpack('<10I', d[8:48])
(kernel_size, kernel_addr, ramdisk_size, ramdisk_addr, second_size, second_addr,
 tags_addr, page_size, header_version, os_version) = f
name=d[48:64].rstrip(b'\x00')
cmdline=d[64:64+512].rstrip(b'\x00')
id4=d[576:608]
extra=d[608:1632]
print('header_version',header_version,'page_size',page_size)
print('kernel_size',kernel_size,'ramdisk_size',ramdisk_size,'second',second_size)
print('os_version',hex(os_version))
print('name',name)
print('cmdline',cmdline.decode('utf8','replace'))
print('id',id4.hex())
print('extra-sha', hashlib.sha1(extra).hexdigest()[:16], extra[:64])
if header_version>=1:
    (recovery_dtbo_size, recovery_dtbo_offset, header_size)=struct.unpack('<IQI', d[1632:1648])
    print('recovery_dtbo',recovery_dtbo_size, recovery_dtbo_offset, 'header_size', header_size)
if header_version>=2:
    (dtb_size,dtb_addr)=struct.unpack('<IQ', d[1648:1660])
    print('dtb_size',dtb_size,'dtb_addr',hex(dtb_addr))
# compute offsets
n=page_size
o=n  # kernel
print('--- layout ---')
print('kernel',o,o+kernel_size)
o+= (kernel_size + n-1)//n*n
print('ramdisk',o,o+ramdisk_size)
o+=(ramdisk_size+n-1)//n*n
if second_size:
    print('second',o,o+second_size); o+=(second_size+n-1)//n*n
print('rest at',o)
