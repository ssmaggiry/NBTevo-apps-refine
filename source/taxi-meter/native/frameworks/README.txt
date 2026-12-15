Put the two head-unit libraries here before running build_taxi.sh:
  libAppFramework.A.so
  libCoreFramework.A.so

They are BMW files from your own head unit (link inputs only, never shipped). On the car they live in
/opt/hmi/ID5/lib/. Copy them over SSH (WinSCP on Windows, or):
From Linux/macOS (binary-safe):
  scp root@HEAD_IP:/opt/hmi/ID5/lib/libAppFramework.A.so  native/frameworks/
  scp root@HEAD_IP:/opt/hmi/ID5/lib/libCoreFramework.A.so native/frameworks/
If /opt/hmi/ID5/lib is empty (uname -a says hu-jacinto), the files are under /net/hu-omap/fs/sda0/... instead.
Do not upload these files anywhere public.
