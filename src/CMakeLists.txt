# This file was automatically generated for projects
# without default 'CMakeLists.txt' file.

FILE(GLOB_RECURSE app_sources ${CMAKE_SOURCE_DIR}/src/*.*)

idf_component_register(SRCS "main.c" 
INCLUDE_DIRS "." 
PRIV_REQUIRES esp_wifi esp_event 
esp_netif nvs_flash 
lwip esp_http_client 
mbedtls esp_http_server 
esp_system esp_hw_support)