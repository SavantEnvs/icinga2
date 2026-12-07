# syntax=docker/dockerfile:1.7
# Commit image for icinga2: builds on the org base (debian + clang + libFuzzer + identities).
FROM ghcr.io/savantenvs/base:20261023

ARG COMMIT
ARG REPO_URL
ARG SOURCE_DATE_EPOCH
ARG SANITIZER_FLAGS
ARG COVERAGE_FLAGS=
ARG MAYHEM_JOBS=

# icinga2 build deps (CMake, Boost, OpenSSL, flex/bison, libedit), all from apt, re-pinned to
# SOURCE_DATE_EPOCH when it is set.
USER root
RUN [ -n "$SOURCE_DATE_EPOCH" ] && repro-sources-list.sh || true ; \
    apt-get update && apt-get install -yq --no-install-recommends \
      cmake make bison flex libssl-dev libedit-dev \
      libboost-dev libboost-coroutine-dev libboost-context-dev libboost-date-time-dev \
      libboost-filesystem-dev libboost-iostreams-dev libboost-thread-dev \
      libboost-program-options-dev libboost-regex-dev libboost-test-dev \
 && rm -rf /var/lib/apt/lists/*
USER mayhem

WORKDIR /mayhem
COPY --chown=2000:2000 . /mayhem

RUN if [ -x /opt/mayhem/ccache/prefill ]; then /opt/mayhem/ccache/prefill bash mayhem/build.sh; \
    else bash mayhem/build.sh; fi

RUN if [ -f mayhem/test.sh ]; then bash mayhem/test.sh; else echo "no mayhem/test.sh"; fi

LABEL org.opencontainers.image.source="${REPO_URL}" \
      org.opencontainers.image.revision="${COMMIT}" \
      rlenv.tier="commit" \
      rlenv.source_date_epoch="${SOURCE_DATE_EPOCH}" \
      rlenv.user="mayhem"

USER mayhem
WORKDIR /mayhem
