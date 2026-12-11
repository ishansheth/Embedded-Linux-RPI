SUMMARY = "Sample Rust application"
DESCRIPTION = "A simple rust application that prints counter"
LICENSE = "CLOSED"

SRC_URI = "\
	file://Cargo.toml \
	file://src/main.rs \	
	file://Cargo.lock \
"

S = "${UNPACKDIR}"

inherit cargo
