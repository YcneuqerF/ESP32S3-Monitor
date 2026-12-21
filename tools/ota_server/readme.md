此目录是用于OTA升级中，电脑作为服务器给ESP32-S3

# 证书和私钥
+ 目录certs存放证书以及私钥，其中包含了两个文件
    - server_cert.pem   证书
    - server_key.pem    私钥
> 私钥不要放入固件、下载目录或git仓库
这两个文件利用git自带的openssl生成，在powershell执行了命令
```powershell
& "F:\Git\usr\bin\openssl.exe" req -x509 -newkey rsa:2048 -noenc -keyout server_key.pem -out server_cert.pem -days 365 -sha256 -subj "/CN=10.214.97.84" -addext "subjectAltName=IP:10.214.97.84"
```
|参数 |	含义|
| :---: | :---: |
|req	|证书请求相关操作|
|-x509	|生成自签名 X.509 证书|
|-newkey rsa:2048	|创建 2048 位 RSA 密钥|
|-noenc	|私钥不使用额外密码加密|
|-keyout	|私钥输出文件|
|-out	|证书输出文件|
|-days 365	|有效期 365 天|
|-sha256	|使用 SHA-256 摘要算法|
|-subj	|设置证书主体信息|
|-addext	|添加证书扩展信息|

以下是证书内容：
```text
PS E:\OTA_Server\certs> & "F:\Git\usr\bin\openssl.exe" x509 -in server_cert.pem -text -noout
Certificate:
    Data:
        Version: 3 (0x2)
        Serial Number:
            78:f6:69:8d:dc:13:66:0c:ea:65:6a:4f:c2:44:d2:ad:16:98:75:1b
        Signature Algorithm: sha256WithRSAEncryption
        Issuer: CN=10.214.97.84
        Validity
            Not Before: Dec 18 06:50:43 2026 GMT
            Not After : Dec 18 06:50:43 2027 GMT
        Subject: CN=10.214.97.84
        Subject Public Key Info:
            Public Key Algorithm: rsaEncryption
                Public-Key: (2048 bit)
                Modulus:
                    00:bd:2e:b8:69:0e:0b:5e:02:56:0b:e9:42:7b:d2:
                    fe:93:f0:50:64:25:d8:cc:17:bd:78:2e:71:8e:d7:
                    68:a9:d2:f4:d6:ef:9b:51:5d:96:a1:5c:0d:70:37:
                    7e:91:ca:15:5f:1a:4a:cc:fd:a4:f4:dd:9a:fe:9a:
                    fa:1f:f3:96:29:0e:1b:fd:e5:65:4c:c3:d7:f5:d5:
                    f0:b9:7b:5b:c4:f6:ce:55:97:61:10:cd:cc:05:43:
                    28:48:ad:da:4b:6e:70:2a:16:c1:02:a7:bd:40:f0:
                    82:2c:e5:89:2f:b4:26:40:47:c3:9f:80:32:43:fa:
                    1f:55:db:d3:ef:37:b0:45:4e:f3:da:a9:9c:04:d5:
                    8a:08:de:9a:37:af:51:c6:aa:cd:71:7c:89:81:9c:
                    27:b0:01:c9:fa:97:38:c2:93:62:14:96:bc:92:ab:
                    da:0f:4e:7b:27:a8:5c:df:f8:c9:d5:5c:f5:36:1e:
                    8e:6f:a6:40:dd:ff:c0:b1:7d:39:29:65:ab:ca:b5:
                    1e:24:45:47:d9:b2:d0:69:c1:ea:a6:a7:4a:aa:1a:
                    a0:f5:15:09:3e:c5:68:f8:af:5c:55:b3:3e:3e:b0:
                    60:4e:a6:2b:65:b6:55:09:83:9a:6d:4f:e0:64:3d:
                    3a:0d:ac:92:9e:fd:f2:3e:37:a9:d9:29:3a:f8:8f:
                    ae:db
                Exponent: 65537 (0x10001)
        X509v3 extensions:
            X509v3 Subject Key Identifier:
                90:4F:D4:35:A5:57:6E:62:2E:56:A7:45:B4:0F:97:B2:B8:A5:AD:F0
            X509v3 Authority Key Identifier:
                90:4F:D4:35:A5:57:6E:62:2E:56:A7:45:B4:0F:97:B2:B8:A5:AD:F0
            X509v3 Basic Constraints: critical
                CA:TRUE
            X509v3 Subject Alternative Name:
                IP Address:10.214.97.84
    Signature Algorithm: sha256WithRSAEncryption
    Signature Value:
        5d:af:88:dc:a1:c3:79:ab:9d:7f:fa:1e:87:8c:ea:11:c8:94:
        47:d6:ef:2a:db:2f:0d:5a:8b:a2:c4:a3:c7:69:7c:15:93:24:
        2b:6f:6a:14:21:ec:01:d8:b4:1a:0c:88:5b:7b:99:15:8e:ef:
        fb:5e:2a:d6:79:0b:51:af:da:2f:19:62:2b:9f:1e:5b:e0:a2:
        89:5c:41:32:ec:58:be:f6:c3:7a:98:80:f6:d9:51:ce:a4:c8:
        0d:a6:3d:9f:b4:17:8d:8f:6c:65:c1:d7:ca:e3:d0:f5:01:35:
        68:1a:dc:2b:de:89:6b:8d:e1:98:03:1e:89:10:a5:5c:f8:52:
        64:64:e2:7e:4d:92:8e:a7:63:a7:e2:6f:f5:4d:19:0d:9f:0d:
        38:96:f5:c7:dd:54:b9:fb:9d:19:33:f7:0d:97:15:e7:12:00:
        96:44:74:5d:51:b5:6c:11:97:99:f6:49:d7:61:f4:6e:f6:a4:
        d1:a7:e0:be:47:28:cf:63:cf:54:04:41:d4:80:0d:ba:97:dc:
        53:24:4e:3a:be:b5:d7:3b:cd:35:31:ec:df:cf:2f:3a:db:8b:
        76:c3:3c:01:7f:86:16:df:98:40:a3:9f:a4:43:82:99:5f:1d:
        f4:18:99:f0:5b:c3:fe:71:d4:5f:ea:75:95:2c:f3:91:f5:62:
        76:08:dc:31
```
+ Issuer和Subject
    - Issuer:  CN=10.214.97.84，issuer表示证书的签发者
    - Subject: CN=10.214.97.84，subject表示证书的持有者
    - 这里两者相同，并且自签名验证通过
+ Subject Alternative Name
    - X509v3 Subject Alternative Name: IP Address:10.214.97.84
    - 这个字段非常重要，后续 ESP32 访问 https://10.214.97.84:8070 时，TLS 客户端可以据此验证服务器身份。
+ Basic Constraints
    - X509v3 Basic Constraints: critical CA:TRUE
    - 说明该证书具有 CA 能力。本次局域网实验可以继续使用它。实际产品中通常会将 CA 证书和服务器终端证书分开管理。


# py脚本写的服务器server.py

服务器工作流程：
```text
创建 HTTP Server
       ↓
创建 SSLContext
       ↓
加载证书和私钥
       ↓
通过 wrap_socket 添加 TLS
       ↓
监听 10.214.97.84:8070
       ↓
等待客户端连接
       ↓
TLS 握手
       ↓
接收 HTTP GET 请求
       ↓
返回 firmware.bin
```
> 这里特意将文件服务根目录限定为 firmware，这样客户端就无法通过普通文件请求下载存放在 certs 中的私钥

## 服务器测试
+ 启动服务器 `python server.py`
    - 预期输出
    ```text
    HTTPS OTA Server started
    https://10.214.97.84:8070/firmware.bin
    ```
+ 验证HTTPS下载，另外开一个powershell输入
    ```powershell
    curl.exe --cacert .\certs\server_cert.pem https://10.214.97.84:8070/firmware.bin -o download.bin
    ```
    - 其中`--cacert`指定客户端信任的证书，这与后续ESP32嵌入可信证书的目的相同
    - 预期输出类似
    ```text
    "GET /firmware.bin HTTP/1.1" 200 -
    ```
+ 验证两个文件的SHA256，powershell分别输入
    ```powershell
    Get-FileHash .\firmware\firmware.bin
    Get-FileHash .\download.bin
    ```
    - 这两个哈希值应该完全一致