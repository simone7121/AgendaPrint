idf_component_register(SRCS "main.cpp" "core.cpp" "printer.cpp" "calendar.cpp" "receipt.cpp" "receipt_text.cpp"
                            "spool.cpp" "observer.cpp" "device_settings.cpp" "network.cpp" "delivery_finalizer.cpp"
    INCLUDE_DIRS "."
    REQUIRES bt nvs_flash esp_wifi esp_event esp_netif esp_http_server esp_http_client
             esp-tls mbedtls json lwip driver esp_driver_usb_serial_jtag spiffs esp_timer esp_partition)
target_compile_features(${COMPONENT_LIB} PUBLIC cxx_std_17)
