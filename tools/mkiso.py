"""Build a bootable-by-XeLL data disc: ISO9660 + Joliet with xenon.elf at the root."""
import sys, pycdlib, io
out, elf, readme = sys.argv[1], sys.argv[2], sys.argv[3]
iso = pycdlib.PyCdlib()
iso.new(interchange_level=1, joliet=3, vol_ident='AUTORAJA', app_ident_str='AUTO RICKSHAW RAJA - libxenon homebrew')
iso.add_file(elf, iso_path='/XENON.ELF;1', joliet_path='/xenon.elf')
iso.add_file(readme, iso_path='/README.TXT;1', joliet_path='/README.txt')
iso.write(out)
iso.close()
print("wrote", out)
