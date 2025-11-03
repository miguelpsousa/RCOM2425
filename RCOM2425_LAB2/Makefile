# ============================
# Parameters
# ============================

# Compiler and Flags
CC = gcc
CFLAGS = -Wall -Wextra -Werror -O3
DEBUG_FLAGS = -g

# Directories
SRC_DIR = src
BIN_DIR = bin

# Executables
EXECUTABLES = getip clientTCP FTPClient

# Server Configuration (Can be overridden via command line)
SERVER_ADDR ?= 192.168.28.96
SERVER_PORT ?= 6000

# ============================
# Phony Targets
# ============================
.PHONY: all debug clean run_client run_ftpclient run_getip

# ============================
# Default Target
# ============================
all: $(BIN_DIR) $(EXECUTABLES:%=$(BIN_DIR)/%)

# ============================
# Directory Creation
# ============================
$(BIN_DIR):
	mkdir -p $(BIN_DIR)

# ============================
# Pattern Rule for Building Executables
# ============================
$(BIN_DIR)/%: $(SRC_DIR)/%.c | $(BIN_DIR)
	$(CC) $(CFLAGS) -o $@ $<

# ============================
# Debug Target: Compile with Debug Flags
# ============================
debug: CFLAGS += $(DEBUG_FLAGS)
debug: clean all

# ============================
# Run Targets
# ============================

# Run clientTCP program with predefined server address and port
run_client: $(BIN_DIR)/clientTCP
	@echo "[INFO] Running clientTCP with SERVER_ADDR=$(SERVER_ADDR) and SERVER_PORT=$(SERVER_PORT)"
	./$(BIN_DIR)/clientTCP $(SERVER_ADDR) $(SERVER_PORT)

# Run FTPClient program with a full FTP URL
# Usage: make run_ftpclient FTP_URL="ftp://user:password@host/path/to/file"
run_ftpclient: $(BIN_DIR)/FTPClient
ifndef FTP_URL
	@echo "[ERROR] Please specify FTP_URL. Usage: make run_ftpclient FTP_URL=\"ftp://user:password@host/path/to/file\""
	@exit 1
else
	@echo "[INFO] Running FTPClient with FTP_URL=$(FTP_URL)"
	./$(BIN_DIR)/FTPClient $(FTP_URL)
endif

# Run getip program to fetch IP of a specified hostname or IP address
# Usage: make run_getip HOSTNAME=localhost
run_getip: $(BIN_DIR)/getip
	@if [ -z "$(HOSTNAME)" ]; then \
		echo "[ERROR] Please specify HOSTNAME. Usage: make run_getip HOSTNAME=<hostname or IP>"; \
	else \
		echo "[INFO] Running getip with HOSTNAME=$(HOSTNAME)"; \
		./$(BIN_DIR)/getip $(HOSTNAME); \
	fi

# ============================
# Clean Target: Remove Binaries
# ============================
clean:
	@echo "[INFO] Cleaning up binaries..."
	rm -f $(BIN_DIR)/getip $(BIN_DIR)/clientTCP $(BIN_DIR)/FTPClient
	@echo "[INFO] Clean complete."
