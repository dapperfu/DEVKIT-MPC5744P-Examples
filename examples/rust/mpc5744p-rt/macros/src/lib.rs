//! Attributes of `mpc5744p-rt`, after `cortex-m-rt-macros`.
//!
//! - `#[entry]` exports `fn() -> !` as `main`, which `startup.S` calls
//! - `#[interrupt]` exports `fn()` under its INTC source name, the symbol
//!   the INTC vector table refers to
//! - `#[exception]` exports `fn()` under its core interrupt name, which makes
//!   the linker script route that vector to a trampoline
//!
//! In all three, `static mut` items at the start of the body are moved out
//! of the function and passed in as `&'static mut` references. The function
//! can only be entered from its vector (it is not callable from Rust), so
//! each reference is unique.

use proc_macro::TokenStream;
use proc_macro2::Span;
use quote::{format_ident, quote};
use syn::spanned::Spanned;
use syn::{parse, parse_macro_input, Error, Ident, Item, ItemFn, ItemStatic, ReturnType, Stmt, Type, Visibility};

/// The core interrupts a program can handle, with their vector offsets.
const EXCEPTIONS: &[&str] = &[
    "CriticalInput",
    "MachineCheck",
    "DataStorage",
    "InstructionStorage",
    "Alignment",
    "Program",
    "PerformanceMonitor",
    "Debug",
    "EfpData",
    "EfpRound",
];

#[proc_macro_attribute]
pub fn entry(args: TokenStream, input: TokenStream) -> TokenStream {
    let f = parse_macro_input!(input as ItemFn);
    if !args.is_empty() {
        return error(Span::call_site(), "#[entry] takes no arguments");
    }
    let diverges = matches!(&f.sig.output, ReturnType::Type(_, t) if matches!(**t, Type::Never(_)));
    if !check_signature(&f) || !diverges {
        return error(f.sig.span(), "#[entry] function must have the signature `[unsafe] fn() -> !`");
    }
    expand(f, "main", "main")
}

#[proc_macro_attribute]
pub fn interrupt(args: TokenStream, input: TokenStream) -> TokenStream {
    let f = parse_macro_input!(input as ItemFn);
    if !args.is_empty() {
        return error(Span::call_site(), "#[interrupt] takes no arguments");
    }
    if !check_signature(&f) || !returns_unit(&f) {
        return error(f.sig.span(), "#[interrupt] handlers must have the signature `[unsafe] fn()`");
    }
    let name = f.sig.ident.to_string();
    expand(f, &name, "interrupt")
}

#[proc_macro_attribute]
pub fn exception(args: TokenStream, input: TokenStream) -> TokenStream {
    let f = parse_macro_input!(input as ItemFn);
    if !args.is_empty() {
        return error(Span::call_site(), "#[exception] takes no arguments");
    }
    let name = f.sig.ident.to_string();
    if !EXCEPTIONS.contains(&name.as_str()) {
        return error(
            f.sig.ident.span(),
            &format!("`{name}` is not a core interrupt; expected one of {}", EXCEPTIONS.join(", ")),
        );
    }
    if !check_signature(&f) || !returns_unit(&f) {
        return error(f.sig.span(), "#[exception] handlers must have the signature `[unsafe] fn()`");
    }
    expand(f, &name, "exception")
}

fn check_signature(f: &ItemFn) -> bool {
    f.sig.constness.is_none()
        && f.sig.asyncness.is_none()
        && f.sig.abi.is_none()
        && f.sig.inputs.is_empty()
        && f.sig.generics.params.is_empty()
        && f.sig.generics.where_clause.is_none()
        && f.sig.variadic.is_none()
        && matches!(f.vis, Visibility::Inherited)
}

fn returns_unit(f: &ItemFn) -> bool {
    match &f.sig.output {
        ReturnType::Default => true,
        ReturnType::Type(_, t) => matches!(&**t, Type::Tuple(t) if t.elems.is_empty()) || matches!(**t, Type::Never(_)),
    }
}

fn error(span: Span, msg: &str) -> TokenStream {
    Error::new(span, msg).to_compile_error().into()
}

/// Splits the leading `static mut` items off the body.
fn take_statics(stmts: Vec<Stmt>) -> parse::Result<(Vec<ItemStatic>, Vec<Stmt>)> {
    let mut statics = Vec::new();
    let mut rest = stmts.into_iter().peekable();
    while let Some(Stmt::Item(Item::Static(s))) = rest.peek() {
        if !matches!(s.mutability, syn::StaticMutability::Mut(_)) {
            break;
        }
        if let Some(Stmt::Item(Item::Static(s))) = rest.next() {
            statics.push(s);
        }
    }
    Ok((statics, rest.collect()))
}

fn expand(f: ItemFn, symbol: &str, kind: &str) -> TokenStream {
    let ItemFn { attrs, sig, block, .. } = f;
    let ident = sig.ident.clone();
    let output = &sig.output;
    let unsafety = &sig.unsafety;
    let (statics, stmts) = match take_statics(block.stmts) {
        Ok(x) => x,
        Err(e) => return e.to_compile_error().into(),
    };

    let inner = format_ident!("__mpc5744p_rt_{}", ident);
    let trampoline = format_ident!("__mpc5744p_rt_{}_trampoline", ident);

    let params = statics.iter().map(|s| {
        let name = &s.ident;
        let ty = &s.ty;
        quote!(#[allow(non_snake_case)] #name: &'static mut #ty)
    });
    let args = statics.iter().map(|s| {
        let attrs = &s.attrs;
        let name = &s.ident;
        let ty = &s.ty;
        let expr = &s.expr;
        quote!({
            #(#attrs)*
            static mut #name: #ty = #expr;
            // SAFETY: only this trampoline, which its vector alone enters,
            // creates the reference.
            unsafe { &mut *(&raw mut #name) }
        })
    });

    // #[interrupt] names are checked against the device's Interrupt enum,
    // which the device crate re-exports as `interrupt` next to the attribute.
    let check = if kind == "interrupt" {
        let name = Ident::new(symbol, ident.span());
        quote!(let _ = interrupt::#name;)
    } else {
        quote!()
    };

    let ret = if kind == "entry" { quote!(-> !) } else { quote!() };
    quote!(
        #[doc(hidden)]
        #[allow(non_snake_case)]
        #[unsafe(export_name = #symbol)]
        pub unsafe extern "C" fn #trampoline() #ret {
            #check
            #[allow(unused_unsafe)]
            unsafe { #inner(#(#args),*) }
        }

        #(#attrs)*
        #[allow(non_snake_case)]
        #[inline(always)]
        #unsafety fn #inner(#(#params),*) #output {
            #(#stmts)*
        }
    )
    .into()
}

