# ELSEA OS – Build Instructions (RC-1)

---

## 1. Prerequisites & Toolchain

The build requires a standard Linux development environment with 32-bit compilation support:

```bash
sudo apt-get update
sudo apt-get install -y gcc-multilib binutils make grub-pc-bin grub-common xorriso mtools qemu-system-x86
```

Pinned toolchain versions utilized for RC-1:
- **GCC**: 13.3.0 (`gcc -m32`)
- **GNU ld**: 2.42
- **GRUB mkrescue**: 2.12
- **xorriso**: 1.5.6

---

## 2. Compilation Sequence

1. **Clean prior artifacts**:
   ```bash
   make clean
   ```

2. **Compile kernel Multiboot binary and userland utilities**:
   ```bash
   make elsea.bin
   ```

3. **Generate compact live installer ISO (`elsea.iso`)**:
   ```bash
   make elsea.iso
   ```

---

## 3. Running Under QEMU

- **Test Live Installer**:
  ```bash
  make run
  ```

- **Test Autonomous Boot from Installed Hard Disk**:
  ```bash
  qemu-system-i386 -m 2048M -drive file=disk.img,format=raw,index=0,media=disk -boot c -smp 4
  ```

