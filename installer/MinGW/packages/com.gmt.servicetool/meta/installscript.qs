function Component() {}

Component.prototype.createOperations = function()
{
    component.createOperations();
    if (systemInfo.productType === "windows") {
        component.addOperation("CreateShortcut", "@TargetDir@/gmt.exe",
            "@StartMenuDir@/GMT (MinGW).lnk",
            "workingDirectory=@TargetDir@", "description=GMT Ground Maintenance Tool (MinGW)");
        component.addOperation("CreateShortcut", "@TargetDir@/gmt.exe",
            "@StartMenuDir@/GMT (MinGW) - sanal ECU ile otomatik.lnk", "--auto",
            "workingDirectory=@TargetDir@", "description=GMT - sanal ECU'ya otomatik bağlan");
        component.addOperation("CreateShortcut", "@TargetDir@/GMTMaintenanceTool.exe",
            "@StartMenuDir@/GMT (MinGW) kaldır.lnk", "workingDirectory=@TargetDir@");
        component.addOperation("CreateShortcut", "@TargetDir@/gmt.exe",
            "@DesktopDir@/GMT (MinGW).lnk",
            "workingDirectory=@TargetDir@", "description=GMT Ground Maintenance Tool (MinGW)");
    }
}