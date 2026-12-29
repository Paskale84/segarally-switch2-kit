FROM docker.io/devkitpro/devkita64:20260219
RUN dkp-pacman -Sy --noconfirm devkitA64 switch-pkg-config
RUN apt-get update && apt-get install -y --no-install-recommends curl ca-certificates cmake make git python3 g++
RUN curl -fsSL -o /tmp/install.sh https://raw.githubusercontent.com/ouncebrew/ounce-devkit/HEAD/install.sh && sh /tmp/install.sh
