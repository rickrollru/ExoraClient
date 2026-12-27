use super::Context;
use std::collections::VecDeque;
type Release = extern "C" fn(Context);
struct Action(Context, Release);
impl Drop for Action {
    fn drop(&mut self) {
        (self.1)(self.0);
    }
}
struct History {
    stacks: [VecDeque<Action>; 2],
    release: Release,
}
#[no_mangle]
extern "C" fn xc_history_new(release: Release) -> *mut History {
    Box::into_raw(Box::new(History {
        stacks: Default::default(),
        release,
    }))
}
#[no_mangle]
unsafe extern "C" fn xc_history_free(p: *mut History) {
    drop(unsafe { Box::from_raw(p) });
}
#[no_mangle]
unsafe extern "C" fn xc_history_clear(p: *mut History) {
    for stack in &mut unsafe { &mut *p }.stacks {
        stack.clear();
    }
}
#[no_mangle]
unsafe extern "C" fn xc_history_count(p: *const History, redo: bool) -> usize {
    unsafe { &*p }.stacks[redo as usize].len()
}
#[no_mangle]
unsafe extern "C" fn xc_history_at(p: *const History, redo: bool, index: usize) -> Context {
    unsafe { &*p }.stacks[redo as usize]
        .get(index)
        .map_or(std::ptr::null_mut(), |a| a.0)
}
#[no_mangle]
unsafe extern "C" fn xc_history_push(p: *mut History, action: Context, limit: i32) {
    let h = unsafe { &mut *p };
    h.stacks[1].clear();
    let undo = &mut h.stacks[0];
    while undo.len() >= limit.max(1) as usize {
        undo.pop_front();
    }
    undo.push_back(Action(action, h.release));
}
#[no_mangle]
unsafe extern "C" fn xc_history_step(p: *mut History, redo: bool) -> Context {
    let h = unsafe { &mut *p };
    let Some(action) = h.stacks[redo as usize].pop_back() else {
        return std::ptr::null_mut();
    };
    let ptr = action.0;
    h.stacks[(!redo) as usize].push_back(action);
    ptr
}

#[test]
fn branch_and_trim() {
    extern "C" fn release(p: Context) {
        unsafe {
            *p.cast::<usize>() += 1;
        }
    }
    let mut dropped = 0usize;
    let p = std::ptr::addr_of_mut!(dropped).cast();
    let history = xc_history_new(release);
    unsafe {
        for _ in 0..4 {
            xc_history_push(history, p, 3);
        }
        assert_eq!(dropped, 1);
        assert_eq!(xc_history_step(history, false), p);
        assert_eq!(xc_history_step(history, true), p);
        xc_history_step(history, false);
        xc_history_push(history, p, 3);
        assert_eq!(xc_history_count(history, true), 0);
        assert_eq!(xc_history_count(history, false), 3);
        assert_eq!(dropped, 2);
        xc_history_free(history);
    }
    assert_eq!(dropped, 5);
}
