import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.Address;
import ghidra.program.model.listing.Function;

public abstract class OdlScript extends GhidraScript {
    // ghidra.sh keeps only lines carrying this prefix.
    protected void out(String text) {
        for (String line : text.split("\n", -1)) {
            System.out.println("@@ " + line);
        }
    }

    protected Function resolveFunction(String nameOrAddress) {
        for (Function function : getGlobalFunctions(nameOrAddress)) {
            return function;
        }
        Address address = currentProgram.getAddressFactory().getAddress(nameOrAddress);
        if (address == null) {
            return null;
        }
        Function function = getFunctionAt(address);
        return function != null ? function : getFunctionContaining(address);
    }

    protected String describe(Address address) {
        Function function = getFunctionContaining(address);
        return address + (function == null ? "" : " in " + function.getName() + "@" + function.getEntryPoint());
    }
}
