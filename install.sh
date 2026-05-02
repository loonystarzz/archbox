#!/bin/bash

# ArchBox Installation Script
# Installs archbox to /opt/archbox with symlink in /usr/local/bin

set -e

# Colors for output
RED='\033[0;31m'
GREEN='\033[0;32m'
YELLOW='\033[1;33m'
NC='\033[0m' # No Color

# Installation paths
INSTALL_DIR="/opt/archbox"
BIN_DIR="/usr/local/bin"
SHARE_DIR="/usr/local/share/archbox"
SCRIPT_NAME="archbox"

# Function to print colored output
print_status() {
    echo -e "${GREEN}[INFO]${NC} $1"
}

print_warning() {
    echo -e "${YELLOW}[WARN]${NC} $1"
}

print_error() {
    echo -e "${RED}[ERROR]${NC} $1"
}

# Check if running as root
check_root() {
    if [[ $EUID -ne 0 ]]; then
        print_error "This script must be run as root (use sudo)"
        exit 1
    fi
}

# Check if archbox binary exists
check_binary() {
    if [[ ! -f "./archbox" ]]; then
        print_error "archbox binary not found in current directory"
        print_error "Please run 'make' first to build the binary"
        exit 1
    fi
}

# Check if required files exist
check_files() {
    if [[ ! -f "./distros.json" ]]; then
        print_error "distros.json not found in current directory"
        exit 1
    fi
    
    if [[ ! -f "./json.h" ]] || [[ ! -f "./json.c" ]]; then
        print_error "JSON library files not found"
        exit 1
    fi
}

# Create installation directory
create_install_dir() {
    print_status "Creating installation directory: $INSTALL_DIR"
    mkdir -p "$INSTALL_DIR"
    
    # Copy binary
    print_status "Installing archbox binary..."
    cp "./archbox" "$INSTALL_DIR/archbox"
    chmod +x "$INSTALL_DIR/archbox"
    
    # Copy configuration
    print_status "Installing configuration files..."
    mkdir -p "$INSTALL_DIR"
    cp "./distros.json" "$INSTALL_DIR/"
    
    # Copy source files (for completeness)
    print_status "Installing source files..."
    cp "./archbox.c" "$INSTALL_DIR/"
    cp "./json.c" "$INSTALL_DIR/"
    cp "./json.h" "$INSTALL_DIR/"
    cp "./Makefile" "$INSTALL_DIR/"
    
    # Copy shared directory if it exists
    if [[ -d "./shared" ]]; then
        print_status "Installing shared data..."
        cp -r "./shared" "$INSTALL_DIR/"
    fi
    
    print_status "Installation files copied successfully"
}

# Create system-wide share directory
create_share_dir() {
    print_status "Creating system share directory: $SHARE_DIR"
    mkdir -p "$SHARE_DIR"
    
    # Copy distros.json to system location
    cp "./distros.json" "$SHARE_DIR/"
    chmod 644 "$SHARE_DIR/distros.json"
    
    print_status "System configuration installed"
}

# Create symlink in PATH
create_symlink() {
    print_status "Creating symlink in $BIN_DIR"
    
    # Remove existing symlink if it exists
    if [[ -L "$BIN_DIR/archbox" ]]; then
        print_warning "Removing existing symlink"
        rm "$BIN_DIR/archbox"
    fi
    
    # Create new symlink
    ln -s "$INSTALL_DIR/archbox" "$BIN_DIR/archbox"
    print_status "Symlink created: $BIN_DIR/archbox -> $INSTALL_DIR/archbox"
}

# Verify installation
verify_installation() {
    print_status "Verifying installation..."
    
    # Check if binary is accessible
    if command -v archbox >/dev/null 2>&1; then
        print_status "archbox is now available in PATH"
        archbox 2>/dev/null | head -5 || true
    else
        print_error "archbox not found in PATH"
        exit 1
    fi
    
    # Check if files are in place
    if [[ -f "$INSTALL_DIR/archbox" ]] && [[ -f "$INSTALL_DIR/distros.json" ]]; then
        print_status "All files installed successfully"
    else
        print_error "Installation verification failed"
        exit 1
    fi
    
    # Check if system share file exists
    if [[ -f "$SHARE_DIR/distros.json" ]]; then
        print_status "System configuration file installed"
    else
        print_warning "System configuration file not found (may be OK)"
    fi
}

# Show post-installation information
show_post_install() {
    echo ""
    print_status "Installation completed successfully!"
    echo ""
    echo "Installation location: $INSTALL_DIR"
    echo "Symlink location: $BIN_DIR/archbox"
    echo "System config: $SHARE_DIR/distros.json"
    echo ""
    echo "You can now use 'archbox' from anywhere:"
    echo "  archbox list"
    echo "  archbox create ubuntu noble amd64"
    echo "  archbox exec mycontainer"
    echo ""
    echo "To uninstall, run:"
    echo "  sudo $INSTALL_DIR/uninstall.sh"
    echo ""
    echo "Getting started:"
    echo "  1. List available distributions: archbox list"
    echo "  2. Create your first container: archbox create ubuntu noble amd64 test"
    echo "  3. Enter the container: archbox exec test"
    echo ""
    echo "For more information, see: $INSTALL_DIR/README.md"
}

# Create uninstall script
create_uninstall_script() {
    cat > "$INSTALL_DIR/uninstall.sh" << 'EOF'
#!/bin/bash

# ArchBox Uninstall Script

set -e

RED='\033[0;31m'
GREEN='\033[0;32m'
NC='\033[0m'

INSTALL_DIR="/opt/archbox"
BIN_DIR="/usr/local/bin"
SHARE_DIR="/usr/local/share/archbox"

print_status() {
    echo -e "${GREEN}[INFO]${NC} $1"
}

print_error() {
    echo -e "${RED}[ERROR]${NC} $1"
}

if [[ $EUID -ne 0 ]]; then
    print_error "This script must be run as root (use sudo)"
    exit 1
fi

print_status "Removing archbox symlink..."
rm -f "$BIN_DIR/archbox"

print_status "Removing system share directory..."
rm -rf "$SHARE_DIR"

print_status "Removing installation directory..."
rm -rf "$INSTALL_DIR"

print_status "ArchBox uninstalled successfully"
EOF
    
    chmod +x "$INSTALL_DIR/uninstall.sh"
    print_status "Created uninstall script: $INSTALL_DIR/uninstall.sh"
}

# Create helper scripts
create_helper_scripts() {
    # Create archbox-list command
    cat > "$BIN_DIR/archbox-list" << 'EOF'
#!/bin/bash
archbox list "$@"
EOF
    chmod +x "$BIN_DIR/archbox-list"
    
    # Create archbox-create command
    cat > "$BIN_DIR/archbox-create" << 'EOF'
#!/bin/bash
archbox create "$@"
EOF
    chmod +x "$BIN_DIR/archbox-create"
    
    # Create archbox-exec command
    cat > "$BIN_DIR/archbox-exec" << 'EOF'
#!/bin/bash
archbox exec "$@"
EOF
    chmod +x "$BIN_DIR/archbox-exec"
    
    print_status "Created helper commands: archbox-list, archbox-create, archbox-exec"
}

# Main installation flow
main() {
    echo "ArchBox Installation Script"
    echo "==========================="
    echo ""
    
    check_root
    check_binary
    check_files
    create_install_dir
    create_share_dir
    create_symlink
    create_uninstall_script
    create_helper_scripts
    verify_installation
    show_post_install
}

# Run main function
main "$@"
