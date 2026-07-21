# Controlled Debian environment for building and grading ft_traceroute.
#
# It installs the system `traceroute` (used ONLY for side-by-side output/timing
# comparison during development; ft_traceroute itself never calls it) and the
# usual build/debug tooling. NET_RAW is granted by docker-compose so the raw
# ICMP receive socket works.
FROM debian:bookworm

RUN apt-get update && apt-get install -y \
    build-essential \
    make \
    gcc \
    traceroute \
    iproute2 \
    iputils-ping \
    valgrind \
    tcpdump \
    ca-certificates \
    && rm -rf /var/lib/apt/lists/*

WORKDIR /ft_traceroute
COPY . /ft_traceroute

CMD ["/bin/bash"]
