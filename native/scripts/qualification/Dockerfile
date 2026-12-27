FROM ubuntu:24.04
RUN apt-get update -qq && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends openssh-server libgl1 libegl1 libopengl0 fonts-dejavu-core python3 ca-certificates && mkdir -p /run/sshd && rm -f /etc/ssh/ssh_host_* && useradd -m -s /bin/sh fixture
ENV QT_QPA_PLATFORM=offscreen FREESCP_KEYCHAIN=off
