FROM debian:buster-slim@sha256:bb3dc79fddbca7e8903248ab916bb775c96ec61014b3d02b4f06043b604726dc
ENV DEBIAN_FRONTEND=noninteractive QT_QPA_PLATFORM=offscreen LANG=C.UTF-8
COPY install-build-deps.sh /opt/dock-proxy-ci/
RUN bash /opt/dock-proxy-ci/install-build-deps.sh
COPY build-dtk.sh dtk-sources.tsv qt511-dtkwidget.patch /opt/dock-proxy-ci/
RUN bash /opt/dock-proxy-ci/build-dtk.sh && rm -rf /tmp/dcc-proxy-dtk
WORKDIR /project
