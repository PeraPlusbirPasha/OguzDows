#pragma once

/*
 * OğuzKöprü/2 session certificate for the OğuzDows Cep firmware.
 *
 * Generated once with:
 *   openssl req -x509 -newkey ec -pkeyopt ec_paramgen_curve:prime256v1 \
 *     -sha256 -nodes -days 3650 -subj "/CN=OguzDows Cep local session"
 *
 * The certificate is self-signed and lives in the firmware, so its pin
 * names the firmware build, not one physical device. Peers verify the
 * announced pin, the same trust level as the unauthenticated discovery
 * datagram. Rotating it changes every peer pin and needs a new firmware.
 */

static const char OGUZ_KOPRU_CERT_PEM[] =
    "-----BEGIN CERTIFICATE-----\n"
    "MIIBoDCCAUWgAwIBAgIUJlMryYJ7FA4Y2dYKcwq5b/hALqUwCgYIKoZIzj0EAwIw\n"
    "JTEjMCEGA1UEAwwaT2d1ekRvd3MgQ2VwIGxvY2FsIHNlc3Npb24wHhcNMjYxMjA5\n"
    "MTYwNjA5WhcNMzYxMjA2MTYwNjA5WjAlMSMwIQYDVQQDDBpPZ3V6RG93cyBDZXAg\n"
    "bG9jYWwgc2Vzc2lvbjBZMBMGByqGSM49AgEGCCqGSM49AwEHA0IABHHnEemF1eNZ\n"
    "O28zVf1QV8wALz3NLMVq/0bg3bCCsdHQyzjS/D7CO/7SE8KcMDe/zfP7RNafu2WB\n"
    "9Yp3mYTr9X6jUzBRMB0GA1UdDgQWBBQ3rN+zKg5QKLVroY8RpsDzMlSgszAfBgNV\n"
    "HSMEGDAWgBQ3rN+zKg5QKLVroY8RpsDzMlSgszAPBgNVHRMBAf8EBTADAQH/MAoG\n"
    "CCqGSM49BAMCA0kAMEYCIQDPt6aQqP2O/b1rJhrBdWFqY6Zh5TqP99PTqQA7aLgJ\n"
    "DwIhANyTRayM+twJgfBxtTYhgmh4i3VCMCBkMI/vzNfDCq94\n"
    "-----END CERTIFICATE-----\n";

static const char OGUZ_KOPRU_KEY_PEM[] =
    "-----BEGIN PRIVATE KEY-----\n"
    "MIGHAgEAMBMGByqGSM49AgEGCCqGSM49AwEHBG0wawIBAQQgoW6g2V3CdVeZDE7+\n"
    "tBmmR5JlA5a5zld35apT7yOWLrahRANCAARx5xHphdXjWTtvM1X9UFfMAC89zSzF\n"
    "av9G4N2wgrHR0Ms40vw+wjv+0hPCnDA3v83z+0TWn7tlgfWKd5mE6/V+\n"
    "-----END PRIVATE KEY-----\n";
