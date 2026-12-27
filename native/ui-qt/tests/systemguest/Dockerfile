FROM debian:bookworm-slim AS guest
ENV DEBIAN_FRONTEND=noninteractive
ARG GUEST_PACKAGES=""
RUN apt-get update -qq && apt-get install -y --no-install-recommends linux-base openssh-server dbus systemd-sysv linux-image-cloud-arm64 busybox-static iproute2 procps kmod file $GUEST_PACKAGES && file /boot/vmlinuz* && rm -f /etc/ssh/ssh_host_* && useradd -m -s /bin/sh test
RUN if [ -x /usr/sbin/dockerd ]; then apt-get install -y --no-install-recommends apparmor; fi
COPY init /init
COPY docker-fixture /docker-fixture
COPY units/ /etc/systemd/system/
RUN chmod 755 /init && mkdir -p /etc/systemd/system/fixture.target.wants && ln -s ../dbus.service /etc/systemd/system/fixture.target.wants/ && ln -s ../fixture-ssh.service /etc/systemd/system/fixture.target.wants/ && ln -s ../fixture-broken.service /etc/systemd/system/fixture.target.wants/
RUN if [ -x /usr/sbin/dockerd ]; then chmod 755 /docker-fixture && ln -s ../fixture-docker.service /etc/systemd/system/fixture.target.wants/; fi
FROM debian:bookworm-slim
RUN apt-get update -qq && apt-get install -y --no-install-recommends qemu-system-arm qemu-utils openssh-client cpio file && rm -rf /var/lib/apt/lists/*
COPY --from=guest / /guest
COPY launch /launch
ENTRYPOINT ["/bin/sh","/launch"]
