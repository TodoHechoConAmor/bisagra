# El icono (.ico, con los tamaños del .icns), y bisagra.rc: icono, manifiesto y datos de versión.  recursos.py ICNS VERSIÓN CARPETA
import struct,sys
icns,ver,o=sys.argv[1:]; d=open(icns,'rb').read(); png={}; p=8
while p<len(d):
    n=struct.unpack('>I',d[p+4:p+8])[0]; b=d[p+8:p+n]; p+=n
    if b[:8]==b'\x89PNG\r\n\x1a\n': w=struct.unpack('>I',b[16:20])[0]; png[w]=b
png=[(w,b) for w,b in sorted(png.items()) if w<=256]; at=6+16*len(png); h=struct.pack('<HHH',0,1,len(png)); c=b''
for w,b in png: h+=struct.pack('<BBBBHHII',w%256,w%256,0,0,1,32,len(b),at+len(c)); c+=b
open(o+'/bisagra.ico','wb').write(h+c)
v=(ver.split('.')+['0']*4)[:4]
def rc(nombre,exe,desc):
    open(f'{o}/{nombre}.rc','w').write(f'''#pragma code_page(65001)
APP ICON "bisagra.ico"
1 24 "{sys.path[0]}/bisagra.manifest"
1 VERSIONINFO FILEVERSION {','.join(v)} PRODUCTVERSION {','.join(v)} FILEOS 0x40004 FILETYPE 1
{{ BLOCK "StringFileInfo" {{ BLOCK "0C0A04B0" {{ VALUE "FileDescription", "{desc}" VALUE "ProductName", "Bisagra" VALUE "FileVersion", "{ver}" VALUE "ProductVersion", "{ver}"
 VALUE "CompanyName", "Bisagra" VALUE "OriginalFilename", "{exe}" VALUE "LegalCopyright", "GPL-3.0" }} }} BLOCK "VarFileInfo" {{ VALUE "Translation", 0x0C0A, 1200 }} }}
''')
rc('bisagra','Bisagra.exe','Bisagra'); rc('instalador','Bisagra-instalador.exe','Instalador de Bisagra')
print([w for w,_ in png])
