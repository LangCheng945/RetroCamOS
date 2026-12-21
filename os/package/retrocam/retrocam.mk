RETROCAM_VERSION = 2.1.0
RETROCAM_SITE = $(BR2_EXTERNAL_RETROCAM_PATH)/..
RETROCAM_SITE_METHOD = local
RETROCAM_DEPENDENCIES = retrocam-lvgl
# Only copy application sources into the package work directory.
RETROCAM_OVERRIDE_SRCDIR_RSYNC_EXCLUSIONS = --exclude=/os --exclude=/build* --exclude=/data --exclude=/stage
RETROCAM_CONF_OPTS = -DBUILD_TESTING=OFF -DRETROCAM_SDL=OFF -DBUILD_SHARED_LIBS=OFF \
	-DRETROCAM_LVGL_SOURCE=$(RETROCAM_LVGL_DIR)

ifeq ($(BR2_PACKAGE_OPENCV4),y)
RETROCAM_DEPENDENCIES += opencv4
RETROCAM_CONF_OPTS += -DRETROCAM_UVC=ON
else
RETROCAM_CONF_OPTS += -DRETROCAM_UVC=OFF
endif

ifeq ($(BR2_PACKAGE_BLUEZ5_UTILS),y)
RETROCAM_DEPENDENCIES += libglib2 host-pkgconf
RETROCAM_CONF_OPTS += -DRETROCAM_BLUEZ=ON
else
RETROCAM_CONF_OPTS += -DRETROCAM_BLUEZ=OFF
endif

define RETROCAM_USERS
	retrocam 320 retrocam 320 * /data /bin/false - RetroCam service
endef

define RETROCAM_INSTALL_INIT_SYSTEMD
	$(INSTALL) -D -m 0755 $(@D)/deploy/retrocam-launch $(TARGET_DIR)/usr/libexec/retrocam-launch
	for unit in retrocam.service retrocam-poweroff.path retrocam-poweroff.service; do \
		$(INSTALL) -D -m 0644 $(@D)/deploy/$$unit $(TARGET_DIR)/usr/lib/systemd/system/$$unit || exit; \
	done
endef
$(eval $(cmake-package))
