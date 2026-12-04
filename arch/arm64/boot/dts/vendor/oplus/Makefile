BLAIR_BASE_DTB += ../qcom/blair.dtb
BLAIR_APQ_BASE_DTB += ../qcom/blairp.dtb

OPLUS_BLAIR_BOARDS += blair-camry-23881-overlay.dtbo\
                      blair-camry-23882-overlay.dtbo\
                      blair-camry-23882-overlay-EU.dtbo


OSCAR_BASE_DTB := oscar/blair-oscar.dtb

OSCAR_BOARDS := \
	oscar/blair-oscar-21141-dvt-overlay.dtbo \
	oscar/blair-oscar-21141-evt-overlay.dtbo \
	oscar/blair-oscar-21141-mp67w-overlay.dtbo \
	oscar/blair-oscar-21141-pvt-eu-overlay.dtbo \
	oscar/blair-oscar-21141-pvt-overlay.dtbo \
	oscar/blair-oscar-21629-overlay.dtbo \
	oscar/blair-oscar-2162B-overlay.dtbo \
	oscar/blair-oscar-216E9-overlay.dtbo \
	oscar/blair-oscar-216EA-overlay.dtbo \
	oscar/blair-oscar-21707-overlay.dtbo \
	oscar/blair-oscar-21708-overlay.dtbo

# Only oscar: the ROM build packs every dtb/dtbo it finds into the images.
dtb-y += $(OSCAR_BASE_DTB) $(OSCAR_BOARDS)
# keep the symbols the overlays resolve against
DTC_FLAGS += -@

always-y	:= $(dtb-y)
subdir-y	:= $(dts-dirs)
clean-files	:= *.dtb *.dtbo
