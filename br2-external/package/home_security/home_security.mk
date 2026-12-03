HOME_SECURITY_VERSION = 1.0
HOME_SECURITY_SITE = $(BR2_EXTERNAL_HOME_SECURITY_PATH)/..
HOME_SECURITY_SITE_METHOD = local
HOME_SECURITY_DEPENDENCIES = libgpiod2

define HOME_SECURITY_BUILD_CMDS
	$(TARGET_MAKE_ENV) $(MAKE) -C $(@D) clean all CC="$(TARGET_CC)"
endef

define HOME_SECURITY_INSTALL_TARGET_CMDS
	$(INSTALL) -D -m 0755 $(@D)/home_security $(TARGET_DIR)/usr/local/bin/home_security
endef

define HOME_SECURITY_INSTALL_INIT_SYSTEMD
	$(INSTALL) -D -m 0644 $(@D)/home_security.service $(TARGET_DIR)/usr/lib/systemd/system/home_security.service
	mkdir -p $(TARGET_DIR)/etc/systemd/system/multi-user.target.wants
	ln -sf /usr/lib/systemd/system/home_security.service $(TARGET_DIR)/etc/systemd/system/multi-user.target.wants/home_security.service
endef

$(eval $(generic-package))
