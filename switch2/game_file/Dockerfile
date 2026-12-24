# What it takes to make the game file (build.sh): devkitA64 and Python. The program itself has the big one, switch2/docker.
# The compiler is the one inside this exact image: everyone's game file comes out of the same tools.
#   docker build -t gowiiinx2-game switch2/game_file
FROM devkitpro/devkita64:latest@sha256:1fc388c3a0d34bd2045a6dadcb1020e069d5f876a187fd705de14b4440c00282
RUN apt-get update && apt-get install -y --no-install-recommends gcc libc6-dev python3 python3-venv && rm -rf /var/lib/apt/lists/* \
 && python3 -m venv /opt/py && /opt/py/bin/pip install --no-cache-dir iced-x86==1.21.0
ENV PATH=/opt/py/bin:$PATH DEVKITPRO=/opt/devkitpro
# GOW3rehooked's shader recipes (GPL-2.0-or-later: hashes and register values, no game data)
RUN mkdir -p /opt/recipes && curl -sSfL -o /opt/recipes/recipes-hash2-aes.bin \
    https://raw.githubusercontent.com/cuesta4/GOW3rehooked/e440a67/assets/shader_cache/recipes-hash2-aes.bin \
 && echo "2260976965f5e4b97fd624178473b7f2eb48be59486719190dbbd10aac7b85d7  /opt/recipes/recipes-hash2-aes.bin" | sha256sum -c
WORKDIR /port
