TCSS 422 Project 3 - starter files

  helloModule.c           the most basic kernel module (start here)
  Makefile                builds the module (make) and memtouch; make clean
  memtouch.c              test program for Part B (built by make)
  snippets/virt2phys.c    page-table walk for one address (you may copy it; cite it)
  snippets/process_loop.c safe loop over processes and VMAs, with TODOs

Build and run:
  make
  sudo insmod helloModule.ko
  sudo dmesg | tail          (or: journalctl -k | tail)
  sudo rmmod helloModule

Do not put this folder under a path that contains spaces.
