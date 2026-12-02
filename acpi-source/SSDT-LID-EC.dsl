DefinitionBlock ("", "SSDT", 2, "CODEX", "LIDFRESH", 0x00000001)
{
    External (\_SB.PC00.LPCB.EC0.LID0, DeviceObj)
    External (\_SB.PC00.LPCB.EC0.PSTA, FieldUnitObj)
    External (\_SB.PC00.LPCB.EC0.LID0.XLID, MethodObj)

    Scope (\_SB.PC00.LPCB.EC0.LID0)
    {
        Method (_LID, 0, Serialized)
        {
            If (_OSI ("Darwin"))
            {
                // Read the EC source instead of the cached GNVS LIDS byte.
                // A single transient closed reading cannot close the display.
                If (\_SB.PC00.LPCB.EC0.PSTA & 0x04) { Return (One) }
                Sleep (50)
                If (\_SB.PC00.LPCB.EC0.PSTA & 0x04) { Return (One) }
                Sleep (50)
                If (\_SB.PC00.LPCB.EC0.PSTA & 0x04) { Return (One) }
                Return (Zero)
            }
            Return (XLID ())
        }
    }
}
