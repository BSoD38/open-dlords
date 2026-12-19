// Lists references to each address or function.
// args: <address-or-function>...
import ghidra.program.model.address.Address;
import ghidra.program.model.listing.Function;
import ghidra.program.model.symbol.Reference;

public class Xrefs extends OdlScript {
    @Override
    public void run() throws Exception {
        for (String argument : getScriptArgs()) {
            Function function = resolveFunction(argument);
            Address target = function != null && getGlobalFunctions(argument).contains(function)
                    ? function.getEntryPoint()
                    : currentProgram.getAddressFactory().getAddress(argument);
            out(argument + " = " + target);
            for (Reference reference : getReferencesTo(target)) {
                out("    <- " + reference.getReferenceType() + " " + describe(reference.getFromAddress()));
            }
        }
    }
}
