# Shared minimal configure switches for Samba 4.10.18 on EchoDrive.
# Sourced by samba-probe.sh (native) and samba-cross-probe.sh (cross).
# Samba 3.5.15 is explicitly NOT an option: it has no SMB2/SMB3.
SAMBA_MINIMAL_CONFIG_ARGS="--without-ad-dc --disable-python --without-json --without-libarchive --without-acl-support --without-systemd --without-gettext --without-ldb-lmdb --without-ldap --without-ads --without-winbind --without-pam --without-ntvfs-fileserver --without-lttng --without-quotas --without-sendfile-support"
