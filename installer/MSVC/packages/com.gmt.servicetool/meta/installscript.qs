function Component() {}

Component.prototype.createOperations = function()
{
    component.createOperations();
    if (systemInfo.productType === "windows") {
        component.addOperation("CreateShortcut", "@TargetDir@/gmt.exe",
            "@StartMenuDir@/GMT (MSVC).lnk",
            "workingDirectory=@TargetDir@", "description=GMT Ground Maintenance Tool (MSVC)");
        component.addOperation("CreateShortcut", "@TargetDir@/gmt.exe",
            "@StartMenuDir@/GMT (MSVC) - sanal ECU ile otomatik.lnk", "--auto",
            "workingDirectory=@TargetDir@", "description=GMT - sanal ECU'ya otomatik bağlan");
        component.addOperation("CreateShortcut", "@TargetDir@/GMTMaintenanceTool.exe",
            "@StartMenuDir@/GMT (MSVC) kaldır.lnk", "workingDirectory=@TargetDir@");
        component.addOperation("CreateShortcut", "@TargetDir@/gmt.exe",
            "@DesktopDir@/GMT (MSVC).lnk",
            "workingDirectory=@TargetDir@", "description=GMT Ground Maintenance Tool (MSVC)");
    }
}