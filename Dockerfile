# Reproducible environment for ptSpar: the C++ tool and the Python scripts.
#
#   docker build -t ptspar .
#   docker run --rm -v "$PWD":/data ptspar -i graph.txt -o sparsified.txt -t 2 -p 0.5 1.0
#   docker run --rm -v "$PWD":/data --entrypoint python3 ptspar /opt/ptspar/python/evaluate.py \
#       --original graph.txt --sparsified sparsified.txt
#
# The base image is pinned by digest (Ubuntu 22.04, GCC 11.4, CMake 3.22).
FROM ubuntu:22.04@sha256:b000e69a50ff940390233025e7a337fb8469b509e2334fa4d018ac30f3e18cdb

ENV DEBIAN_FRONTEND=noninteractive \
    PIP_NO_CACHE_DIR=1 \
    PIP_DISABLE_PIP_VERSION_CHECK=1

RUN apt-get update \
 && apt-get install -y --no-install-recommends g++ cmake make python3 python3-pip \
 && rm -rf /var/lib/apt/lists/*

WORKDIR /opt/ptspar
COPY requirements.txt .
RUN pip3 install -r requirements.txt

COPY . .
RUN cmake -S . -B build -DCMAKE_BUILD_TYPE=Release \
 && cmake --build build -j "$(nproc)" \
 && ctest --test-dir build --output-on-failure

ENV PATH=/opt/ptspar/build:/opt/ptspar/scripts:$PATH \
    PTSPAR=/opt/ptspar/build/ptspar
WORKDIR /data
ENTRYPOINT ["ptspar"]
CMD ["--help"]
