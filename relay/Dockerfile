FROM docker.io/library/python:3.13-alpine@sha256:2dafa4c95926379dcc636436837cce19e084c7c42cf65f141e011529febca06e
LABEL org.opencontainers.image.title="Asterix & Obelix co-op relay" \
      org.opencontainers.image.source="https://github.com/derlocke-ng/asterix-remastered"
WORKDIR /app
COPY relay.py /app/relay.py
USER 65532:65532
EXPOSE 29297/udp
ENTRYPOINT ["python3", "-I", "-B", "-u", "/app/relay.py"]
CMD ["--bind", "0.0.0.0"]
