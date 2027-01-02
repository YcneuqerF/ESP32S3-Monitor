'''
项目                IP
电脑WLAN        10.214.97.84
ESP32-S3       10.214.97.166
手机热点网关     10.214.97.231
子网掩码        255.255.255.0
'''
import ssl
from http.server import ThreadingHTTPServer, SimpleHTTPRequestHandler
from functools import partial
from pathlib import Path
from datetime import datetime
from time import monotonic, sleep

# server setting
# 在电脑cmd用ipconfig查看（WLAN那个ipv4地址）
HOST = "10.214.97.84"
PORT = 8070

# 获取当前脚本所在目录
BASE_DIR = Path(__file__).resolve().parent

# 证书、私钥及firmware目录
CERT_FILE = BASE_DIR / "certs" / "server_cert.pem"
KEY_FILE = BASE_DIR / "certs" / "server_key.pem"
FIRMWARE_DIR = BASE_DIR / "firmware"

class OtaRequsetHandler(SimpleHTTPRequestHandler):
    def copyfile(self, source, outputfile):
        chunk_size = 16 * 1024 # 每次写16kiB
        sent = 0
        ip, port = self.client_address
        stalled = False

        def log(message):
            stamp = datetime.now().isoformat(timespec="milliseconds")
            print(f"{stamp} [{ip}:{port}] {message}", flush=True)

        while chunk := source.read(chunk_size):
            end = sent + len(chunk)
            log(f"WRITE_BEGIN offset = {sent} size = {len(chunk)}")
            # monotonic()用来测一次写入花了多久，异常时保留raise
            started = monotonic()

            try:
                outputfile.write(chunk)
            except OSError as exc:
                elapsed = monotonic() - started
                log(f"WRITE_ERROR offset={sent} elapsed={elapsed:.3f}s "
                    f"error={exc!r}")
                raise
            sent = end

            # stall for 40s
            if sent >= 128 * 1024 and not stalled:
                log("STALLING 60s...")
                sleep(60)
                stalled = True

            elapsed = monotonic() - started
            log(f"WRITE_DONE total={sent} elapsed={elapsed:.3f}s")
        log(f"RESPONSE_DONE total = {sent}")

def main():
    # 指定HTTP文件服务的根目录
    handler = partial(OtaRequsetHandler,
                      directory = str(FIRMWARE_DIR))
    print(f"server root dir:{FIRMWARE_DIR}")
    # 创建HTTP服务器
    server = ThreadingHTTPServer((HOST, PORT), handler)

    # 创建TLS上下文
    context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)

    # 加载服务器证书及私钥
    context.load_cert_chain(certfile = CERT_FILE, keyfile= KEY_FILE)

    # 为服务器Sokcet添加TLS支持
    server.socket = context.wrap_socket(server.socket, server_side= True)

    print("HTTP OTA Server started")
    print(f"https://{HOST}:{PORT}/firmware.bin")

    try:
        server.serve_forever()
    except KeyboardInterrupt:
        print("Server stopped by keyboard Interrupt")
    finally:
        server.server_close()

if __name__ == "__main__":
    main()