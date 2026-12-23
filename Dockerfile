# OpenBonk NX — Switch loader & Steam data packer container
#
# Builds openbonk-unity.nro (devkitA64 + libnx + deko3d + uam + vkdk) and
# provides the JDK + Python environment needed to run prepare.py / pack.py
# against your own Steam copy of Megabonk — no local devkitPro or Unity needed.
FROM devkitpro/devkita64:latest

RUN apt-get update && apt-get install -y --no-install-recommends \
      cmake \
      curl \
      git \
      make \
      ninja-build \
      openjdk-17-jdk-headless \
      patch \
      python3 \
      xxd \
    && rm -rf /var/lib/apt/lists/*

# Install Switch portlibs required by the loader (video/audio/compression) and uam shader compiler
RUN dkp-pacman -Syu --noconfirm \
      deko3d \
      libnx \
      switch-bzip2 \
      switch-dav1d \
      switch-ffmpeg \
      switch-zlib \
      uam \
    && dkp-pacman -Scc --noconfirm

WORKDIR /workspace
CMD ["bash", "switch/loader/build.sh", "Release"]
