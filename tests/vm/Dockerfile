# Builds the module against Ubuntu's kernel headers and boots that same kernel
# in a throwaway QEMU virtual machine. The host kernel is never touched.
ARG UBUNTU=24.04
FROM ubuntu:${UBUNTU}

RUN apt-get update && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends \
        build-essential linux-headers-generic linux-image-generic \
        qemu-system-x86 busybox-static bash-static cpio gzip kmod

COPY run_in_vm.sh vm_init.sh /opt/vm/
RUN sed -i 's/\r$//' /opt/vm/*.sh

CMD ["bash", "/opt/vm/run_in_vm.sh"]
