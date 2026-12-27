FROM debian:bookworm-slim
RUN apt-get update -qq && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends openssh-server python3 cron && rm -f /etc/ssh/ssh_host_* && mkdir -p /run/sshd && useradd -m -s /bin/sh test
CMD ["sleep","360"]
