// What a Plain app does in the browser. Every screen works without it; with it, screens are better.
// This file is the only copy: plainc/values.py reads it and tools/make_app_files.py puts it into runtime/web.c,
// both without comment lines and indentation, so the interpreter and native programs send the same page.
// Write it so that taking out comment lines and indentation changes nothing: no comment after code on a line.
(function () {
  // Tables: a click on a column's title sorts by it (again: the other way); a search box when there are more than 5 rows.
  document.querySelectorAll("[data-table]").forEach(function (box) {
    var table = box.querySelector("table"), body = table.tBodies[0], rows = [].slice.call(body.rows);
    var heads = [].slice.call(table.tHead.rows[0].cells), by = -1, dir = 1;
    var value = function (row, i) {
      var cell = row.cells[i];
      return cell.className == "num" ? parseFloat(cell.textContent.replace(/,/g, "")) : cell.textContent.toLowerCase();
    };
    heads.forEach(function (th, i) {
      if (rows.length && rows.every(function (r) { return r.cells[i].className == "num"; })) th.className = "num";
      th.querySelector("button").addEventListener("click", function () {
        dir = by == i ? -dir : 1;
        by = i;
        heads.forEach(function (h) { h.removeAttribute("aria-sort"); });
        th.setAttribute("aria-sort", dir == 1 ? "ascending" : "descending");
        rows.sort(function (a, b) {
          var x = value(a, i), y = value(b, i);
          return (x < y ? -1 : x > y ? 1 : 0) * dir;
        });
        rows.forEach(function (r) { body.appendChild(r); });
      });
    });
    var search = box.querySelector(".search"), none = box.querySelector(".none");
    if (rows.length > 5) {
      search.hidden = false;
      search.addEventListener("keydown", function (e) { if (e.key == "Enter") e.preventDefault(); });
      search.addEventListener("input", function () {
        var words = search.value.toLowerCase().trim(), shown = 0;
        rows.forEach(function (r) {
          r.hidden = words != "" && r.textContent.toLowerCase().indexOf(words) < 0;
          if (!r.hidden) shown++;
        });
        none.hidden = shown > 0;
      });
    }
  });
  // Tabs: a click or the arrow keys pick one; the choice is kept while the visitor stays (also after a tap).
  document.querySelectorAll(".tabs").forEach(function (box, n) {
    var tabs = [].slice.call(box.querySelector(".tablist").children);
    var panels = [].slice.call(box.children).filter(function (c) { return c.getAttribute("role") == "tabpanel"; });
    var key = "tab " + location.pathname + " " + n;
    var pick = function (i, focus) {
      tabs.forEach(function (t, j) {
        t.setAttribute("aria-selected", i == j ? "true" : "false");
        t.tabIndex = i == j ? 0 : -1;
        panels[j].hidden = i != j;
      });
      if (focus) tabs[i].focus();
      try { sessionStorage.setItem(key, i); } catch (e) {}
    };
    tabs.forEach(function (t, i) {
      t.id = "tab-" + n + "-" + i;
      panels[i].id = "panel-" + n + "-" + i;
      panels[i].tabIndex = 0;
      t.setAttribute("aria-controls", panels[i].id);
      panels[i].setAttribute("aria-labelledby", t.id);
      t.addEventListener("click", function () { pick(i); });
      t.addEventListener("keydown", function (e) {
        var to = {ArrowRight: i + 1, ArrowLeft: i - 1, Home: 0, End: tabs.length - 1}[e.key];
        if (to === undefined) return;
        e.preventDefault();
        pick((to + tabs.length) % tabs.length, true);
      });
    });
    var kept = null;
    try { kept = sessionStorage.getItem(key); } catch (e) {}
    if (kept !== null && tabs[+kept]) pick(+kept);
  });
  // Dialogs: the button before a dialog opens it; Close, Escape or a click outside it closes it.
  var outside = function (d, e) {
    var r = d.getBoundingClientRect();
    return e.clientX < r.left || e.clientX > r.right || e.clientY < r.top || e.clientY > r.bottom;
  };
  document.querySelectorAll("dialog.dialog").forEach(function (d) {
    d.previousElementSibling.addEventListener("click", function () { d.showModal(); });
    d.querySelector(".close").addEventListener("click", function () { d.close(); });
    d.addEventListener("click", function (e) { if (e.target == d && outside(d, e)) d.close(); });
  });
  // Boxes that check themselves: a tap checks the boxes it uses (data-checks) before it is sent. A wrong box gets
  // its message under it, and the message goes as soon as the box is right. The program checks them again.
  var problem = function (box) {
    var d = box.dataset, v = box.value, bad = box.validity && box.validity.badInput;
    if (d.number && bad) return d.number;
    if (d.required && v == "") return d.required;
    if (v == "") return "";
    if (d.like) {
      try {
        if (!new RegExp("^(?:" + d.like + ")$").test(v)) return d.likeMessage;
      } catch (e) {}
    }
    if (d.range) {
      var lo = box.getAttribute("min") || box.getAttribute("minlength");
      var hi = box.getAttribute("max") || box.getAttribute("maxlength");
      var x = box.type == "number" ? parseFloat(v) : v.length;
      if (x < +lo || x > +hi) return d.range;
    }
    return "";
  };
  var mark = function (box) {
    var said = problem(box), m = document.getElementById(box.getAttribute("aria-describedby"));
    if (said) box.setAttribute("aria-invalid", "true");
    else box.removeAttribute("aria-invalid");
    if (m) m.textContent = said;
    return said;
  };
  document.querySelectorAll("form").forEach(function (f) { f.noValidate = true; });
  document.addEventListener("click", function (e) {
    var b = e.target.closest && e.target.closest("button[data-checks]"), wrong = null;
    if (!b) return;
    b.dataset.checks.split(" ").forEach(function (name) {
      var box = b.form.elements[name];
      if (box && mark(box) && !wrong) wrong = box;
    });
    if (wrong) {
      e.preventDefault();
      e.stopPropagation();
      wrong.focus();
    }
  }, true);
  document.addEventListener("input", function (e) {
    if (e.target.getAttribute && e.target.getAttribute("aria-invalid")) mark(e.target);
  });
  // Asking first (ask "..." first): the question in a dialog; only its second button sends the form.
  var ask = null, asking = null;
  document.addEventListener("click", function (e) {
    var b = e.target.closest && e.target.closest("button[data-ask]");
    if (!b || b.dataset.asked) return;
    e.preventDefault();
    if (!ask) {
      ask = document.createElement("dialog");
      ask.className = "dialog ask";
      ask.setAttribute("role", "alertdialog");
      ask.appendChild(document.createElement("p")).id = "ask-text";
      ask.setAttribute("aria-describedby", "ask-text");
      var row = ask.appendChild(document.createElement("div")), no = document.createElement("button");
      row.className = "actions";
      no.type = "button";
      no.className = "quiet";
      no.textContent = "Cancel";
      no.addEventListener("click", function () { ask.close(); });
      row.appendChild(no);
      var yes = row.appendChild(document.createElement("button"));
      yes.type = "button";
      yes.addEventListener("click", function () {
        ask.close();
        asking.dataset.asked = "1";
        asking.click();
        delete asking.dataset.asked;
      });
      ask.addEventListener("click", function (e) { if (e.target == ask && outside(ask, e)) ask.close(); });
      document.body.appendChild(ask);
    }
    asking = b;
    ask.querySelector("p").textContent = b.dataset.ask;
    ask.querySelector(".actions button:last-child").textContent = b.textContent;
    ask.showModal();
    ask.querySelector(".quiet").focus();
  });
})();
